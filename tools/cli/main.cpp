// mist: create, build and run games from the command line.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

namespace {

constexpr const char* kUsage = R"(usage: mist <command>

  new <dir>                     create a game project
  build [options]               build the game in the current directory
  run [options] [-- args...]    build, then run it
    --release                   optimised, without checks
    --android                   an APK; run installs and starts it over USB
  version                       show the engine versions there are, and the game's
  doctor                        check that the needed tools are installed

A game is built with the engine version in its file .mist-version.

Run a game with `-- --frames 60 --screenshot shot.png` to capture a frame.
)";

std::string quote(const std::string& s) {
#ifdef _WIN32
    return '"' + s + '"';
#else
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    return out + "'";
#endif
}

std::string join(const std::vector<std::string>& args) {
    std::string command;
    for (const std::string& a : args) command += (command.empty() ? "" : " ") + quote(a);
    return command;
}

int run(const std::vector<std::string>& args) {
    const std::string command = join(args);
#ifdef _WIN32
    return std::system(('"' + command + '"').c_str()); // cmd.exe strips the outer quotes
#else
    const int status = std::system(command.c_str());
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1;
#endif
}

// What a command prints; empty if it fails. Its complaints are not shown.
std::string output_of(const std::vector<std::string>& args) {
#ifdef _WIN32
    FILE* pipe = _popen(('"' + join(args) + " 2>NUL\"").c_str(), "r");
#else
    FILE* pipe = popen((join(args) + " 2>/dev/null").c_str(), "r");
#endif
    if (!pipe) return {};
    std::string out;
    std::array<char, 4096> part;
    while (const size_t n = std::fread(part.data(), 1, part.size(), pipe)) out.append(part.data(), n);
#ifdef _WIN32
    return _pclose(pipe) == 0 ? out : std::string();
#else
    return pclose(pipe) == 0 ? out : std::string();
#endif
}

// The engine checkout that this tool belongs to. Releases are its git tags, v0.1.0 and so on.
fs::path sdk_root() {
    const char* env = std::getenv("MIST_SDK");
    fs::path root = env && *env ? env : MIST_SDK_DEFAULT;
    if (!fs::exists(root / "cmake/mist.cmake"))
        throw std::runtime_error("no engine SDK at " + root.string() + " (set MIST_SDK to its location)");
    return fs::absolute(root);
}

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + path.string());
    return {std::istreambuf_iterator<char>(in), {}};
}

using Version = std::array<int, 3>;

std::string text(const Version& v) {
    return std::to_string(v[0]) + '.' + std::to_string(v[1]) + '.' + std::to_string(v[2]);
}

// Reads "0.1" or "0.1.2" and returns how many numbers there were, or 0 if it is neither.
int parse_version(const std::string& s, Version& v) {
    v = {};
    int count = 0;
    for (size_t at = 0; count < 3;) {
        const size_t end = std::min(s.find('.', at), s.size());
        if (end == at || end - at > 6 || s.find_first_not_of("0123456789", at) < end) return 0;
        v[size_t(count++)] = std::stoi(s.substr(at, end - at));
        if (end == s.size()) return count >= 2 ? count : 0;
        at = end + 1;
    }
    return 0;
}

// Oldest first.
std::vector<Version> releases() {
    std::vector<Version> all;
    std::istringstream tags(output_of({"git", "-C", sdk_root().string(), "tag", "--list", "v*"}));
    for (std::string tag; std::getline(tags, tag);)
        if (Version v; parse_version(tag.substr(1), v) == 3) all.push_back(v);
    std::sort(all.begin(), all.end());
    return all;
}

// The sources of a release, taken out of the checkout's history when first needed.
fs::path release_dir(const Version& version) {
    const fs::path root = sdk_root(), dir = root / "versions" / text(version);
    if (fs::exists(dir)) return dir;
    std::cout << "mist: preparing engine " << text(version) << '\n' << std::flush;
    // Made beside the final path and renamed, so that an interrupted copy is never used.
    fs::path part = dir;
    part += ".tmp";
    fs::remove_all(part);
    fs::create_directories(part);
    const std::vector<std::vector<std::string>> steps{
        {"init", "--quiet"},
        {"fetch", "--quiet", "--depth", "1", "file://" + root.generic_string(), "refs/tags/v" + text(version)},
        {"checkout", "--quiet", "FETCH_HEAD"}};
    for (const std::vector<std::string>& step : steps) {
        std::vector<std::string> args{"git", "-C", part.string()};
        args.insert(args.end(), step.begin(), step.end());
        if (run(args)) throw std::runtime_error("cannot take engine " + text(version) + " out of " + root.string());
    }
    fs::rename(part, dir);
    return dir;
}

constexpr const char* kVersionFile = ".mist-version";

// What the game asks for: "0.1" is the newest 0.1.x, which only ever gets fixes; "0.1.2" is
// exactly that; "dev", or no file, is the checkout as it is.
std::string wanted_version(const fs::path& game) {
    if (!fs::exists(game / kVersionFile)) return "dev";
    std::istringstream in(read_file(game / kVersionFile));
    std::string word;
    in >> word;
    return word;
}

fs::path engine_for(const fs::path& game) {
    const std::string wanted = wanted_version(game);
    if (wanted == "dev") return sdk_root();
    Version v;
    const int numbers = parse_version(wanted, v);
    if (!numbers)
        throw std::runtime_error(std::string(kVersionFile) + " must hold a version such as 0.1, or dev; not '" +
                                 wanted + "'");
    const std::vector<Version> all = releases();
    for (auto r = all.rbegin(); r != all.rend(); ++r)
        if (std::equal(v.begin(), v.begin() + numbers, r->begin())) return release_dir(*r);
    throw std::runtime_error("this game needs engine " + wanted + ", which " + sdk_root().string() +
                             " does not have; `git fetch --tags` there may bring it");
}

// Works from any subdirectory of the game.
fs::path project_root() {
    for (fs::path dir = fs::current_path();; dir = dir.parent_path()) {
        const fs::path file = dir / "CMakeLists.txt";
        if (fs::exists(file) && read_file(file).find("mist_add_game") != std::string::npos) return dir;
        if (dir == dir.parent_path()) break;
    }
    throw std::runtime_error("not inside a game project (create one with `mist new <dir>`)");
}

int cmd_new(const fs::path& arg) {
    const fs::path dir = fs::absolute(arg).lexically_normal();
    const std::string name = dir.has_filename() ? dir.filename().string() : dir.parent_path().filename().string();
    if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
                            std::string::npos)
        throw std::runtime_error("project names may only contain letters, digits, - and _");
    if (fs::exists(dir) && !fs::is_empty(dir)) throw std::runtime_error(dir.string() + " is not empty");

    // From the release it will be built with: the checkout may have moved on.
    const std::vector<Version> all = releases();
    const fs::path engine = all.empty() ? sdk_root() : release_dir(all.back());
    const std::string version =
        all.empty() ? "dev" : std::to_string(all.back()[0]) + '.' + std::to_string(all.back()[1]);

    fs::create_directories(dir);
    fs::copy(engine / "templates/game", dir, fs::copy_options::recursive);
    fs::rename(dir / "gitignore", dir / ".gitignore");
    std::vector<fs::path> files{dir / "CMakeLists.txt"};
    for (const auto& entry : fs::recursive_directory_iterator(dir / "src")) files.push_back(entry.path());
    for (const fs::path& file : files) {
        std::string text = read_file(file);
        const std::string token = "@NAME@";
        for (size_t at = 0; (at = text.find(token, at)) != std::string::npos; at += name.size())
            text.replace(at, token.size(), name);
        std::ofstream(file, std::ios::binary) << text;
    }
    std::ofstream(dir / kVersionFile, std::ios::binary) << version << '\n';
    std::cout << "created " << dir.string() << " for engine " << version << "\nnext: cd " << quote(arg.string()) << " && mist run\n";
    return 0;
}

struct Target {
    bool release = false;
    bool android = false;
};

fs::path build_dir(const fs::path& root, Target t) {
    return root / "build" / (std::string(t.android ? "android-" : "") + (t.release ? "release" : "debug"));
}

int cmd_build(const fs::path& root, Target target) {
    const fs::path out = build_dir(root, target), engine = engine_for(root);
    // What `mist` needs from every release, old ones included: these variables, the toolchain
    // file, and the files mist_run_target and mist_app_id in the build directory.
    const fs::path built_with = out / "mist_engine";
    if (!fs::exists(out / "build.ninja") || !fs::exists(built_with) || read_file(built_with) != engine.string()) {
        std::vector<std::string> args{"cmake", "--fresh", "-S", root.string(), "-B", out.string(), "-G", "Ninja",
                                      std::string("-DCMAKE_BUILD_TYPE=") + (target.release ? "Release" : "Debug"),
                                      "-DMIST_SDK=" + engine.string(),
                                      "-DMIST_DEPS=" + (sdk_root() / "third_party").string()};
        if (target.android)
            args.push_back("-DCMAKE_TOOLCHAIN_FILE=" + (engine / "cmake/android-toolchain.cmake").string());
        if (const int status = run(args)) return status;
        std::ofstream(built_with, std::ios::binary) << engine.string();
    }
    if (target.android) return run({"cmake", "--build", out.string()});
    // clangd looks for this in the project root.
    const fs::path link = root / "compile_commands.json";
    std::error_code ec;
    if (!fs::exists(link)) {
        fs::remove(link, ec); // a dangling link
        fs::create_symlink(fs::relative(out / "compile_commands.json", root), link, ec);
        if (ec) fs::copy_file(out / "compile_commands.json", link, ec); // Windows without symlink rights
    }
    return run({"cmake", "--build", out.string()});
}

fs::path android_home() {
    if (const char* sdk = std::getenv("ANDROID_HOME"); sdk && *sdk) return sdk;
    const char* home = std::getenv("HOME");
    return fs::path(home ? home : "") / "Android/Sdk";
}

// Installs and starts the game, then shows its log until it ends.
int run_on_android(const fs::path& out, const std::vector<std::string>& game_args) {
    const std::string adb = (android_home() / "platform-tools/adb").string();
    const std::string id = read_file(out / "mist_app_id");
    if (const int status = run({adb, "install", "-r", read_file(out / "mist_run_target")})) return status;

    std::string start = "am start -S -W -n " + id + "/mist.engine.GameActivity";
    if (!game_args.empty()) {
        std::string list;
        for (const std::string& a : game_args) {
            if (!list.empty()) list += ',';
            for (char c : a) list += c == ',' ? std::string("\\,") : std::string(1, c);
        }
        start += " --esa args " + quote(list);
    }
    // What the game logs through SDL, by category, and Java exceptions.
    const std::string show = "SDL/APP:V SDL/ERROR:V SDL/ASSERT:V SDL/VIDEO:V SDL/RENDER:V SDL/INPUT:V "
                             "SDL/AUDIO:V SDL/CUSTOM:V AndroidRuntime:E '*:S'";
    // Runs on the device. A crash is reported by another process, into a log of its own.
    const std::string script = "since=$(date '+%m-%d %H:%M:%S.000'); " + start + " >/dev/null || exit 1; "
        "pid=$(pidof " + id + "); "
        "if [ -n \"$pid\" ]; then logcat -v brief --pid=$pid " + show + " & log=$!; "
        "while [ \"$(pidof " + id + ")\" = \"$pid\" ]; do sleep 0.5; done; sleep 0.5; kill $log; fi; "
        "logcat -d -v brief -b crash -T \"$since\"";
    return run({adb, "shell", script});
}

int cmd_run(const fs::path& root, Target target, const std::vector<std::string>& game_args) {
    if (const int status = cmd_build(root, target)) return status;
    const fs::path out = build_dir(root, target);
    if (target.android) return run_on_android(out, game_args);
    std::vector<std::string> args{read_file(out / "mist_run_target")};
    args.insert(args.end(), game_args.begin(), game_args.end());
    return run(args);
}

int cmd_version() {
    std::cout << "checkout: " << sdk_root().string() << " (" << MIST_VERSION << ")\nreleases:";
    const std::vector<Version> all = releases();
    for (const Version& v : all) std::cout << ' ' << text(v);
    std::cout << (all.empty() ? " none\n" : "\n");
    fs::path game;
    try {
        game = project_root();
    } catch (const std::exception&) {
        return 0; // not in a game
    }
    std::cout << "this game: " << wanted_version(game) << ", built with " << engine_for(game).string() << '\n';
    return 0;
}

int cmd_doctor() {
#ifdef _WIN32
    const std::string find = "where ", quiet = " >NUL 2>NUL";
#else
    const std::string find = "command -v ", quiet = " >/dev/null 2>&1";
#endif
    bool ok = true;
    auto report = [](const char* state, const std::string& what) { std::cout << "  " << state << "  " << what << '\n'; };
    for (const char* tool : {"cmake", "ninja", "git", "slangc"}) {
        const bool found = std::system((find + tool + quiet).c_str()) == 0;
        ok = ok && found;
        report(found ? "ok     " : "MISSING", tool);
    }
    // Only needed for --android.
    std::error_code ec;
    const fs::path sdk = android_home();
    const bool java = std::system((find + "javac" + quiet).c_str()) == 0;
    report(java ? "ok     " : "missing", "javac (for Android)");
    for (const char* part : {"platform-tools", "build-tools", "platforms", "ndk"})
        report(fs::is_directory(sdk / part, ec) ? "ok     " : "missing", (sdk / part).string() + " (for Android)");
    std::cout << "sdk: " << sdk_root().string() << '\n';
    return ok ? 0 : 1;
}

int dispatch(const std::vector<std::string>& args) {
    if (args.empty() || args[0] == "-h" || args[0] == "--help" || args[0] == "help") {
        std::cout << kUsage;
        return args.empty() ? 2 : 0;
    }
    const std::string& command = args[0];
    if (command == "new" && args.size() == 2) return cmd_new(args[1]);
    if (command == "version" && args.size() == 1) return cmd_version();
    if (command == "doctor" && args.size() == 1) return cmd_doctor();
    if (command == "build" || command == "run") {
        Target target;
        std::vector<std::string> game_args;
        for (size_t i = 1; i < args.size(); ++i) {
            if (args[i] == "--release") {
                target.release = true;
            } else if (args[i] == "--android") {
                target.android = true;
            } else if (args[i] == "--" && command == "run") {
                game_args.assign(args.begin() + long(i) + 1, args.end());
                break;
            } else {
                throw std::runtime_error("unknown option " + args[i]);
            }
        }
        const fs::path root = project_root();
        return command == "build" ? cmd_build(root, target) : cmd_run(root, target, game_args);
    }
    std::cerr << kUsage;
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return dispatch({argv + 1, argv + argc});
    } catch (const std::exception& e) {
        std::cerr << "mist: " << e.what() << '\n';
        return 1;
    }
}
