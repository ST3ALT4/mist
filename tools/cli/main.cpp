// mist: create, build and run games from the command line.
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

namespace {

constexpr const char* kUsage = R"(usage: mist <command>

  new <dir>                     create a game project
  build [--release]             build the game in the current directory
  run [--release] [-- args...]  build, then run it
  doctor                        check that the needed tools are installed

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

int run(const std::vector<std::string>& args) {
    std::string command;
    for (const std::string& a : args) command += (command.empty() ? "" : " ") + quote(a);
#ifdef _WIN32
    return std::system(('"' + command + '"').c_str()); // cmd.exe strips the outer quotes
#else
    const int status = std::system(command.c_str());
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1;
#endif
}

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

    fs::create_directories(dir);
    fs::copy(sdk_root() / "templates/game", dir, fs::copy_options::recursive);
    fs::rename(dir / "gitignore", dir / ".gitignore");
    for (const char* file : {"CMakeLists.txt", "src/main.cpp"}) {
        std::string text = read_file(dir / file);
        const std::string token = "@NAME@";
        for (size_t at = 0; (at = text.find(token, at)) != std::string::npos; at += name.size())
            text.replace(at, token.size(), name);
        std::ofstream(dir / file, std::ios::binary) << text;
    }
    std::cout << "created " << dir.string() << "\nnext: cd " << quote(arg.string()) << " && mist run\n";
    return 0;
}

fs::path build_dir(const fs::path& root, bool release) { return root / "build" / (release ? "release" : "debug"); }

int cmd_build(const fs::path& root, bool release) {
    const fs::path out = build_dir(root, release);
    if (!fs::exists(out / "build.ninja")) {
        const int status = run({"cmake", "-S", root.string(), "-B", out.string(), "-G", "Ninja",
                                std::string("-DCMAKE_BUILD_TYPE=") + (release ? "Release" : "Debug"),
                                "-DENG_SDK=" + sdk_root().string()});
        if (status) return status;
    }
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

int cmd_run(const fs::path& root, bool release, const std::vector<std::string>& game_args) {
    if (const int status = cmd_build(root, release)) return status;
    std::vector<std::string> args{read_file(build_dir(root, release) / "mist_run_target")};
    args.insert(args.end(), game_args.begin(), game_args.end());
    return run(args);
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
    if (command == "doctor" && args.size() == 1) return cmd_doctor();
    if (command == "build" || command == "run") {
        bool release = false;
        std::vector<std::string> game_args;
        for (size_t i = 1; i < args.size(); ++i) {
            if (args[i] == "--release") {
                release = true;
            } else if (args[i] == "--" && command == "run") {
                game_args.assign(args.begin() + long(i) + 1, args.end());
                break;
            } else {
                throw std::runtime_error("unknown option " + args[i]);
            }
        }
        const fs::path root = project_root();
        return command == "build" ? cmd_build(root, release) : cmd_run(root, release, game_args);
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
