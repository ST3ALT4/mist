#include "lighting.h"

#include <cstring>
#include <iterator>

namespace mist {
namespace {

constexpr int kShadowMapSize = 2048;

// Must match Frame in shaders/mist/frame.slang.
struct Frame {
    mat4 view_proj;
    mat4 inverse_view_proj;
    mat4 shadow_view_proj;
    vec4 size;      // zw: 1 / size of the image
    vec4 depth;     // xy: from depth to distance. z: time. w: pixels per unit
    vec4 eye;
    vec4 ahead;
    vec4 to_sun;    // w: shadow texel in the world
    vec4 sun_side;  // w: shadow texel in uv
    vec4 sun_color;
    vec4 ambient;   // w: number of point lights
    struct {
        vec4 position_radius, color;
    } lights[kMaxPointLights];
};

constexpr auto kDepthStages =
    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;

} // namespace

Lighting::Lighting(Gpu& gpu) : gpu_(gpu) {
    shadow_map_ = gpu_.create_image({kShadowMapSize, kShadowMapSize}, kShadowFormat,
                                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                    VK_IMAGE_ASPECT_DEPTH_BIT, false);

    // Smooth comparisons are optional, but nearly every GPU has them.
    VkFormatProperties format;
    vkGetPhysicalDeviceFormatProperties(gpu_.physical, kShadowFormat, &format);
    const bool linear = format.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.compareEnable = VK_TRUE;
    sampler.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    check(vkCreateSampler(gpu_.device, &sampler, nullptr, &sampler_), "vkCreateSampler");

    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = uint32_t(std::size(bindings));
    layout.pBindings = bindings;
    check(vkCreateDescriptorSetLayout(gpu_.device, &layout, nullptr, &layout_), "vkCreateDescriptorSetLayout");

    const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kFramesInFlight},
                                          {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kFramesInFlight}};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = kFramesInFlight;
    pool.poolSizeCount = uint32_t(std::size(sizes));
    pool.pPoolSizes = sizes;
    check(vkCreateDescriptorPool(gpu_.device, &pool, nullptr, &pool_), "descriptor pool");

    for (int i = 0; i < kFramesInFlight; ++i) {
        buffers_[i] = gpu_.create_buffer(sizeof(Frame), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        VkDescriptorSetAllocateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        info.descriptorPool = pool_;
        info.descriptorSetCount = 1;
        info.pSetLayouts = &layout_;
        check(vkAllocateDescriptorSets(gpu_.device, &info, &sets_[i]), "vkAllocateDescriptorSets");

        const VkDescriptorBufferInfo buffer{buffers_[i].handle, 0, sizeof(Frame)};
        const VkDescriptorImageInfo image{sampler_, shadow_map_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet writes[2]{};
        writes[0].sType = writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = writes[1].dstSet = sets_[i];
        writes[0].descriptorCount = writes[1].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].pBufferInfo = &buffer;
        writes[1].dstBinding = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1].pImageInfo = &image;
        vkUpdateDescriptorSets(gpu_.device, 2, writes, 0, nullptr);
    }
}

Lighting::~Lighting() {
    for (Buffer& b : buffers_) gpu_.destroy(b);
    vkDestroyDescriptorPool(gpu_.device, pool_, nullptr);
    vkDestroyDescriptorSetLayout(gpu_.device, layout_, nullptr);
    vkDestroySampler(gpu_.device, sampler_, nullptr);
    gpu_.destroy(shadow_map_);
}

void Lighting::prepare(const Camera& camera, const Picture& picture, const Sun& sun, int frame) {
    const float aspect = picture.size.x / picture.size.y;
    const SunBasis basis = sun_basis(sun.direction);
    const ShadowFit shadow = fit_shadow(camera, aspect, basis, kShadowMapSize);
    has_shadows_ = sun.color != vec3(0);
    pick_lights(lights_, camera.target);

    Frame data{};
    data.view_proj = camera.view_proj(aspect);
    data.inverse_view_proj = glm::inverse(data.view_proj);
    data.shadow_view_proj = shadow.view_proj;
    data.size = vec4(picture.size, 1.0f / float(picture.extent.width), 1.0f / float(picture.extent.height));
    constexpr float range = Camera::near - Camera::far; // negative
    data.depth = vec4(Camera::near * Camera::far / range, Camera::far / range, picture.time, picture.size.y / 720);
    data.ahead = vec4(camera.forward(), 0);
    data.eye = vec4(camera.target - camera.forward() * camera.distance, 1);
    data.to_sun = vec4(basis.to_sun, shadow.texel);
    data.sun_side = vec4(basis.side, 1.0f / kShadowMapSize);
    data.sun_color = vec4(sun.color, 0);
    data.ambient = vec4(sun.ambient, float(lights_.size()));
    for (size_t i = 0; i < lights_.size(); ++i) {
        const auto& [position, light] = lights_[i];
        data.lights[i].position_radius = vec4(position, light.radius);
        data.lights[i].color = vec4(light.color, 0);
    }
    std::memcpy(buffers_[frame].mapped, &data, sizeof data);
    check(vmaFlushAllocation(gpu_.allocator, buffers_[frame].allocation, 0, sizeof data), "flush");
}

void Lighting::begin_shadows(VkCommandBuffer cmd) const {
    // The map is shared by all frames in flight, so wait until the previous one has read it.
    barrier(cmd, shadow_map_.handle, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, kDepthStages,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);

    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = shadow_map_.view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth.clearValue.depthStencil = {1.0f, 0};
    const VkRect2D area{{0, 0}, {kShadowMapSize, kShadowMapSize}};
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea = area;
    rendering.layerCount = 1;
    rendering.pDepthAttachment = &depth;
    vkCmdBeginRendering(cmd, &rendering);
    const VkViewport viewport{0, 0, float(kShadowMapSize), float(kShadowMapSize), 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &area);
}

void Lighting::end_shadows(VkCommandBuffer cmd) const {
    vkCmdEndRendering(cmd);
    barrier(cmd, shadow_map_.handle, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

} // namespace mist
