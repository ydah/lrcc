#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _XOPEN_SOURCE 700
#endif
#include "src/lrcc.h"

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <stdint.h>
extern int _NSGetExecutablePath(char *, uint32_t *);
#endif

static Arena driver;
static char *tmpdir, **temps;
static int ntemps;

typedef enum { AUTO, C_SOURCE, PREPROCESSED, OBJECT } Language;
typedef struct {
    char *path;
    Language lang;
    char *output;
} Input;

static Language language(char *file) {
    const char *ext = strrchr(file, '.');
    if (ext && (!strcmp(ext, ".o") || !strcmp(ext, ".a"))) return OBJECT;
    if (ext && !strcmp(ext, ".i")) return PREPROCESSED;
    return C_SOURCE;
}

static void cleanup(void) {
    for (int i = 0; i < ntemps; i++) unlink(temps[i]);
    if (tmpdir) rmdir(tmpdir);
    release(&driver);
}

static void fail(const char *msg, const char *arg) {
    fprintf(stderr, "lrcc: %s%s%s\n", msg, arg ? ": " : "", arg ? arg : "");
    exit(1);
}

static char *join(const char *a, const char *b) {
    size_t n = strlen(a), m = strlen(b);
    char *result = alloc_mem(&driver, n + m + 1);
    memcpy(result, a, n);
    memcpy(result + n, b, m + 1);
    return result;
}

static char *directory(const char *file) {
    const char *slash = strrchr(file, '/');
    if (!slash) return "./";
    size_t n = slash - file + 1;
    char *dir = alloc_mem(&driver, n + 1);
    memcpy(dir, file, n);
    return dir;
}

static const char *headers(const char *exe) {
    char path[PATH_MAX];
#ifdef __linux__
    if (realpath("/proc/self/exe", path)) exe = path;
#else
#ifdef __APPLE__
    char executable[PATH_MAX];
    uint32_t size = sizeof executable;
    if (!_NSGetExecutablePath(executable, &size)) exe = executable;
#endif
    if (realpath(exe, path)) exe = path;
#endif
    return join(directory(exe), "include");
}

static char *default_output(const char *file, const char *suffix) {
    const char *name = strrchr(file, '/');
    name = name ? name + 1 : file;
    char *out = join(name, suffix);
    char *dot = strrchr(name, '.');
    if (dot) strcpy(out + (dot - name), suffix);
    return out;
}

static char *temporary(const char *suffix) {
    char name[32];
    snprintf(name, sizeof name, "/%d%s", ntemps, suffix);
    char *path = join(tmpdir, name);
    temps[ntemps++] = path;
    return path;
}

static void cc(char **args) {
    pid_t pid = fork();
    if (pid == -1) fail("fork", strerror(errno));
    if (!pid) {
        execvp("cc", args);
        perror("lrcc: cc");
        _exit(1);
    }
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) fail("waitpid", strerror(errno));
    if (!WIFEXITED(status) || WEXITSTATUS(status)) fail("cc failed", NULL);
}

static char *operand(int argc, char **argv, int *i) {
    if (*i + 1 == argc) fail("missing argument for", argv[*i]);
    return argv[++*i];
}

static const char *pp_option(const char *arg) {
    static const char *options[] = {"-D", "-U", "-I", "-iquote", "-isystem", "-idirafter"};
    for (size_t i = 0; i < sizeof options / sizeof *options; i++)
        if (!strncmp(arg, options[i], strlen(options[i]))) return options[i];
    return NULL;
}

static void write_source(const Parser *options, Input input, const char *path) {
    Parser p = *options;
    p.cpp_output = input.lang == PREPROCESSED;
    p.out = path ? fopen(path, "w") : stdout;
    if (!p.out) fail(path, strerror(errno));
    int result = translate(&p, input.path);
    bool error = ferror(p.out) || fflush(p.out);
    if (p.out != stdout && fclose(p.out)) error = true;
    if (error) fail("cannot write", path ? path : "stdout");
    if (result) exit(1);
}

static void publish(char *result, char *out, Input *inputs, int count) {
    if (!strcmp(out, "/dev/null")) return;
    struct stat dst;
    if (stat(out, &dst) == 0) {
        if (!S_ISREG(dst.st_mode)) fail("not a regular output file", out);
        for (int i = 0; i < count; i++) {
            struct stat src;
            if (!stat(inputs[i].path, &src) && dst.st_dev == src.st_dev && dst.st_ino == src.st_ino)
                fail("output would overwrite input", out);
        }
    } else if (errno != ENOENT) {
        fail(out, strerror(errno));
    }
    if (rename(result, out)) fail(out, strerror(errno));
}

int main(int argc, char **argv) {
    if (atexit(cleanup)) return 1;
    Parser options = {.standard = 23};
    options.include_dir = headers(argv[0]);
    options.opts = alloc_mem(&driver, argc * sizeof(char *));
    Input *inputs = alloc_mem(&driver, argc * sizeof(Input));
    Language lang = AUTO;
    char **link = alloc_mem(&driver, (argc + 8) * sizeof(char *));
    int count = 0, nlink = 0;
    link[nlink++] = "cc";
#ifdef __APPLE__
    options.darwin = true;
    link[nlink++] = "-arch";
    link[nlink++] = "x86_64";
#endif
    bool assembly = false, object = false, math = false;
    char *out = NULL;
    for (int i = 1; i < argc; i++) {
        char *arg = argv[i];
        const char *prefix;
        if (*arg != '-' || !arg[1])
            inputs[count++] = (Input){arg, lang == AUTO ? language(arg) : lang, NULL};
        else if (!strcmp(arg, "-lm")) math = true;
        else if (!strcmp(arg, "-c")) object = true;
        else if (!strcmp(arg, "-S")) assembly = true;
        else if (!strcmp(arg, "-E")) options.preprocess_only = true;
        else if (!strcmp(arg, "-P")) options.no_markers = true;
        else if (!strcmp(arg, "-fsyntax-only")) options.syntax_only = true;
        else if (!strcmp(arg, "-verify")) options.verify = options.syntax_only = true;
        else if (!strcmp(arg, "-fdump-ast")) options.dump_ast = options.syntax_only = true;
        else if (!strcmp(arg, "-fdump-ir")) options.dump_ir = true;
        else if (!strcmp(arg, "--trace-parser")) options.trace_parser = true;
        else if (!strcmp(arg, "--trace-ctx")) options.trace_ctx = true;
        else if (!strcmp(arg, "-ffreestanding")) options.freestanding = true;
        else if (!strcmp(arg, "-fno-atomics")) options.no_atomics = true;
        else if (!strcmp(arg, "-nostdinc")) options.nostdinc = true;
        else if (!strcmp(arg, "-g")) options.debug = true;
        else if (!strcmp(arg, "-O0") || !strcmp(arg, "-O1")) options.optimize = arg[2] == '1';
        else if (!strcmp(arg, "-Werror")) options.werror = true;
        else if (!strncmp(arg, "-std=", 5)) {
            options.gnu = !strcmp(arg, "-std=gnu23");
            if (options.gnu || !strcmp(arg, "-std=c23")) options.standard = 23;
            else if (!strcmp(arg, "-std=c17")) options.standard = 17;
            else if (!strcmp(arg, "-std=c11")) options.standard = 11;
            else fail("unsupported language standard", arg);
        }
        else if (!strcmp(arg, "--target=x86_64-linux-gnu")) options.darwin = false;
        else if (!strncmp(arg, "-o", 2)) out = arg[2] ? arg + 2 : operand(argc, argv, &i);
        else if (!strcmp(arg, "-x")) {
            char *name = operand(argc, argv, &i);
            if (!strcmp(name, "cpp-output")) lang = PREPROCESSED;
            else if (!strcmp(name, "c")) lang = C_SOURCE;
            else if (!strcmp(name, "none")) lang = AUTO;
            else fail("unsupported language", name);
        } else if ((prefix = pp_option(arg))) {
            options.opts[options.nopts++] = strcmp(arg, prefix) ? arg : join(prefix, operand(argc, argv, &i));
        } else fail("unknown option", arg);
    }

    if (!count) fail("no input files", NULL);
    bool text = options.preprocess_only || options.syntax_only || options.dump_ir;
    bool linking = !text && !assembly && !object;
    if (out && count > 1 && !linking) fail("multiple inputs with a single output", out);
    if (linking && !out) out = "a.out";
    if (!text && !linking && !out) {
        for (int i = 0; i < count; ++i) {
            inputs[i].output = default_output(inputs[i].path, assembly ? ".s" : ".o");
            for (int j = 0; j < i; ++j)
                if (!strcmp(inputs[i].output, inputs[j].output))
                    fail("multiple inputs would write", inputs[i].output);
        }
    }
    if (out && !strcmp(out, "-") && !assembly && !text) fail("binary output requires a file", NULL);
#ifdef __APPLE__
    if (!options.darwin && !assembly && !text) fail("Linux target requires -S on macOS", NULL);
#endif

    // Stage outputs beside their destination so a failed build leaves old files intact.
    bool stream = out ? !strcmp(out, "-") : text;
    if (!stream) {
        char *parent = out ? directory(out) : "./";
        if (out && !strcmp(out, "/dev/null")) parent = "/tmp/";
        if (*parent == '-' || *parent == '@') parent = join("./", parent);
        char *dir = join(parent, ".lrcc-XXXXXX");
        temps = alloc_mem(&driver, (2 * count + 1) * sizeof(char *));
        tmpdir = mkdtemp(dir);
        if (!tmpdir) fail(dir, strerror(errno));
    }
    for (int i = 0; i < count; i++) {
        char *file = inputs[i].path;
        if (inputs[i].lang == OBJECT) {
            if (!linking) fail("expected C source", file);
            link[nlink++] = *file == '@' ? join("./", file) : file;
            continue;
        }
        if (stream) {
            write_source(&options, inputs[i], NULL);
            continue;
        }
        char *s = temporary(".s");
        write_source(&options, inputs[i], s);
        char *result = s;
        if (!text && !assembly) {
            result = temporary(".o");
            char *assemble[] = {"cc",
#ifdef __APPLE__
                "-arch", "x86_64",
#endif
                "-c", s, "-o", result, NULL};
            cc(assemble);
        }
        if (linking) {
            link[nlink++] = result;
        } else {
            publish(result, out ? out : inputs[i].output, inputs, count);
        }
    }
    if (linking) {
        char *exe = temporary(".out");
        link[nlink++] = join(options.include_dir, "/../liblrcc.a");
        if (!options.darwin && !options.no_atomics) link[nlink++] = "-latomic";
        if (math) link[nlink++] = "-lm";
        link[nlink++] = "-o";
        link[nlink++] = exe;
        cc(link);
        publish(exe, out, inputs, count);
    }
    return 0;
}
