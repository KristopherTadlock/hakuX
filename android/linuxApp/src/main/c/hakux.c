/*
 * hakuX for Linux — bin/hakux, the supervisor: it starts the app (Java) or the
 * game program, one at a time, and passes SIGTERM on
 * (docs/linux/design/01-run-contract.md). From Joey64's joey64_run.c
 * (GPL-3.0-or-later), cut down to that contract.
 *
 *   hakux                 the library; a game chosen there, then the library again
 *   hakux <disc | dash>   this game, then the end
 *
 * Only one of the two is ever in memory: the Java process has ended before the
 * game starts. A C program and not a shell script because it holds a lock, and
 * must not lose a SIGTERM between two children.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define RUN_GAME 10             /* the app's code: run the game in next.args */
#define EXIT_NOT_STARTED 3
#define EXIT_RUNNING 4
#define EXIT_CRASH 70
#define NOT_EXECUTED 127
#define GRACE_S 10              /* from SIGTERM to SIGKILL: a game ends its frame and its disk first */
#define ARGS_MAX (1 << 20)

static char *g_app, *g_cache, *g_run;   /* the install; cache/; cache/run/ */
static sigset_t g_signals, g_old_mask;
static bool g_ending;                   /* SIGTERM came: nothing more is started */

static char *str(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static char *str(const char *fmt, ...)
{
    char *s = NULL;
    va_list ap;
    va_start(ap, fmt);
    if (vasprintf(&s, fmt, ap) < 0) {
        abort();
    }
    va_end(ap);
    return s;
}

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fputs("hakux: ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

static const char *env(const char *name)
{
    const char *v = getenv(name);
    return v && *v ? v : NULL;
}

static void make_dirs(const char *path)
{
    char *p = str("%s", path);
    for (char *c = p + 1; *c; c++) {
        if (*c == '/') {
            *c = 0;
            mkdir(p, 0755);
            *c = '/';
        }
    }
    mkdir(p, 0755);
    free(p);
}

/* A whole file, a NUL after it; NULL: none, or larger than max. */
static char *read_file(const char *path, size_t max, size_t *size)
{
    FILE *f = fopen(path, "re");
    if (!f) {
        return NULL;
    }
    char *buf = malloc(max + 1);
    const size_t n = buf ? fread(buf, 1, max + 1, f) : 0;
    fclose(f);
    if (!buf || n > max) {
        free(buf);
        return NULL;
    }
    buf[n] = 0;
    if (size) {
        *size = n;
    }
    return buf;
}

/* A growing argument list, ended by a NULL. */
typedef struct Args {
    char **v;
    size_t n, cap;
} Args;

static void add(Args *a, char *s)
{
    if (a->n + 2 > a->cap) {
        a->cap = a->cap ? a->cap * 2 : 32;
        a->v = realloc(a->v, a->cap * sizeof(*a->v));
        if (!a->v) {
            abort();
        }
    }
    a->v[a->n++] = s;
    a->v[a->n] = NULL;
}

/* ---- where things are ---- */

/* The install's folder: this program is in its bin/ (a link to it is resolved). */
static bool find_app(void)
{
    char *self = realpath("/proc/self/exe", NULL);
    char *slash = self ? strrchr(self, '/') : NULL;
    if (!slash) {
        return false;
    }
    *slash = 0;
    slash = strrchr(self, '/');
    if (!slash) {
        return false;
    }
    *slash = 0;
    g_app = self;
    return true;
}

static void find_home(void)
{
    char *home;
    if (env("HAKUX_HOME")) {
        home = str("%s", env("HAKUX_HOME"));
    } else if (env("XDG_DATA_HOME")) {
        home = str("%s/hakux", env("XDG_DATA_HOME"));
    } else {
        home = str("%s/.local/share/hakux", env("HOME") ? env("HOME") : "");
    }
    g_cache = str("%s/cache", home);
    g_run = str("%s/run", g_cache);
    make_dirs(g_run);
    free(home);
}

/* Held as long as this process lives; the children don't inherit it. */
static bool lock(void)
{
    char *path = env("XDG_RUNTIME_DIR") ? str("%s/hakux.lock", env("XDG_RUNTIME_DIR")) : str("%s/hakux.lock", g_run);
    const int fd = open(path, O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (fd < 0) {
        /* no lock can be kept there: better a game than none */
        say("%s: %s; going on without a lock", path, strerror(errno));
        free(path);
        return true;
    }
    free(path);
    return flock(fd, LOCK_EX | LOCK_NB) == 0;
}

/* ---- the Java side ---- */

/* The memory tier: HAKUX_TIER, else by the device's memory (HAKUX_MEMINFO: a test's). */
static const char *memory_tier(void)
{
    static const char *const names[] = { "small", "medium", "large" };
    const char *want = env("HAKUX_TIER");
    for (unsigned i = 0; want && i < 3; i++) {
        if (!strcmp(want, names[i])) {
            return names[i];
        }
    }
    long long kb = 0;
    FILE *f = fopen(env("HAKUX_MEMINFO") ? env("HAKUX_MEMINFO") : "/proc/meminfo", "re");
    char line[256];
    while (f && fgets(line, sizeof(line), f)) {
        if (sscanf(line, "MemTotal: %lld kB", &kb) == 1) {
            break;
        }
    }
    if (f) {
        fclose(f);
    }
    /* a "1 GB" device reports less than 1 GiB, a "4 GB" one about 3.7 */
    return kb <= 0 ? "medium" : kb < 1536 * 1024 ? "small" : kb < 3584 * 1024 ? "medium" : "large";
}

static int is_jar(const struct dirent *e)
{
    const size_t n = strlen(e->d_name);
    return n > 4 && !strcmp(e->d_name + n - 4, ".jar");
}

static uint32_t hash(uint32_t h, const char *text)
{
    for (const char *c = text; *c; c++) {
        h = (h ^ (uint8_t)*c) * 16777619u;      /* FNV-1a */
    }
    return h;
}

/* The app's jars, and what a class archive's use hangs on: Java refuses one
 * made when a jar had another folder or time. */
typedef struct Jars {
    char *path;                         /* the class path */
    long long time;                     /* every jar's time; -1: they differ */
    uint32_t id;                        /* of the install (its version, commit and folder) and the times */
} Jars;

/* Every jar of lib/app, by name: a class archive is only good for the same
 * order again, and "lib/app/" + "*" would be in the folder's own. */
static Jars read_jars(void)
{
    char *version = str("%s/share/hakux/VERSION", g_app);
    char *text = read_file(version, 4096, NULL);
    char *dir = str("%s/lib/app", g_app);
    struct dirent **e = NULL;
    const int n = scandir(dir, &e, is_jar, alphasort);
    Jars j = { str("%s", ""), -1, hash(hash(2166136261u, text ? text : "dev"), g_app) };
    for (int i = 0; i < n; i++) {
        char *jar = str("%s/%s", dir, e[i]->d_name);
        char *more = str("%s%s%s", j.path, i ? ":" : "", jar);
        struct stat st;
        const long long time = stat(jar, &st) == 0 ? (long long)st.st_mtime : -1;
        char *mark = str(" %lld", time);
        j.time = i == 0 || time == j.time ? time : -1;
        j.id = hash(j.id, mark);
        free(mark);
        free(j.path);
        j.path = more;
        free(jar);
        free(e[i]);
    }
    free(e);
    free(dir);
    free(text);
    free(version);
    return j;
}

/* Deletes the cache's class archives but those whose name ends in keep (NULL: all). */
static void drop_archives(const char *keep)
{
    DIR *d = opendir(g_cache);
    for (struct dirent *e; d && (e = readdir(d));) {
        const size_t n = strlen(e->d_name), k = keep ? strlen(keep) : 0;
        if (!strncmp(e->d_name, "classes-", 8) && n > 4 && !strcmp(e->d_name + n - 4, ".jsa") &&
            !(keep && n > k && !strcmp(e->d_name + n - k, keep))) {
            char *old = str("%s/%s", g_cache, e->d_name);
            unlink(old);
            free(old);
        }
    }
    if (d) {
        closedir(d);
    }
}

/* The release's own class archive of a mode, or NULL: there is none, or Java
 * would refuse it, as the install's folder or a jar's time is not the one it was
 * made with. lib/classes/made-for has both: "<time> <folder>". */
static char *ready_archive(const char *mode, const Jars *jars)
{
    char *path = str("%s/lib/classes/made-for", g_app);
    char *text = read_file(path, 4096, NULL);
    char *here = str("%lld %s\n", jars->time, g_app);
    const bool same = text && !strcmp(text, here);
    free(here);
    free(text);
    free(path);
    path = str("%s/lib/classes/%s.jsa", g_app, mode);
    if (same && access(path, R_OK) == 0) {
        return path;
    }
    free(path);
    return NULL;
}

/*
 * The class archive (CDS) of a mode, one each as they load different classes:
 * the release's, which is only read. Else one in the cache, which Java writes as
 * the mode ends for the first time; those Java would refuse for ever are deleted.
 */
static void add_class_archive(Args *a, const char *mode, const Jars *jars)
{
    char *ready = ready_archive(mode, jars);
    if (ready) {
        drop_archives(NULL);
        /* never with AutoCreate: Java ends with 1 when it can't write the file */
        add(a, str("-XX:SharedArchiveFile=%s", ready));
        return;
    }
    char *mine = str("-%08x.jsa", jars->id);
    drop_archives(mine);
    add(a, "-XX:+AutoCreateSharedArchive");
    add(a, str("-XX:SharedArchiveFile=%s/classes-%s%s", g_cache, mode, mine));
}

/* lib/hakux.jvmopts: options a line, "[tier]" before those of one tier only. */
static void add_jvm_options(Args *a, const char *tier)
{
    char *path = str("%s/lib/hakux.jvmopts", g_app);
    char *text = read_file(path, 65536, NULL);
    free(path);
    bool on = true;
    char *save = NULL;
    for (char *l = text ? strtok_r(text, "\r\n", &save) : NULL; l; l = strtok_r(NULL, "\r\n", &save)) {
        if (*l == '[') {
            on = !strncmp(l + 1, tier, strlen(tier)) && l[1 + strlen(tier)] == ']';
        } else if (on && *l == '-') {
            add(a, l);                  /* text stays: this process is short of nothing */
        }
    }
}

static Args java_args(const char *mode, const char *disc)
{
    Args a = {0};
    char *tmp = str("%s/tmp", g_cache);
    make_dirs(tmp);
    add(&a, str("%s/runtime/bin/java", g_app));
    add_jvm_options(&a, memory_tier());
    const Jars jars = read_jars();
    add_class_archive(&a, mode, &jars);
    add(&a, str("-Djava.io.tmpdir=%s", tmp));
    add(&a, str("-Dhakux.install=%s", g_app));
    add(&a, str("-Dskiko.library.path=%s/lib/native", g_app));
    add(&a, "-cp");
    add(&a, jars.path);
    add(&a, "com.rfandango.haku_x.linux.MainKt");
    add(&a, str("--mode=%s", mode));
    if (disc) {
        add(&a, (char *)disc);
    }
    return a;
}

/* ---- the game's side ---- */

/* cache/run/next.args as the game program's arguments; none: a list of its name only. */
static Args game_args(void)
{
    Args a = {0};
    char *path = str("%s/next.args", g_run);
    size_t size = 0;
    char *text = read_file(path, ARGS_MAX, &size);
    unlink(path);
    free(path);
    add(&a, str("%s/lib/hakux-game", g_app));
    for (char *p = text; p && p < text + size; p += strlen(p) + 1) {
        add(&a, p);
    }
    return a;
}

/* ---- the children ---- */

/*
 * Runs argv to its end; its wait status. SIGTERM, SIGINT and SIGHUP reach it as
 * SIGTERM; one that hasn't ended GRACE_S later is killed.
 */
static int run(char **argv)
{
    const pid_t parent = getpid();
    const pid_t pid = fork();
    if (pid < 0) {
        say("fork: %s", strerror(errno));
        return NOT_EXECUTED << 8;
    }
    if (pid == 0) {
        /* never left behind holding the display, however this process ends */
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        if (getppid() != parent) {
            _exit(NOT_EXECUTED);
        }
        sigprocmask(SIG_SETMASK, &g_old_mask, NULL);
        execv(argv[0], argv);
        say("%s: %s", argv[0], strerror(errno));
        _exit(NOT_EXECUTED);
    }
    struct timespec kill_at = {0};
    bool killed = false;
    for (;;) {
        int status;
        if (waitpid(pid, &status, WNOHANG) == pid) {
            return status;
        }
        struct timespec wait = { 3600, 0 }, now;
        if (g_ending && !killed) {
            clock_gettime(CLOCK_MONOTONIC, &now);
            wait.tv_sec = kill_at.tv_sec - now.tv_sec;
            if (wait.tv_sec <= 0) {
                say("%s has not ended %d s after SIGTERM: killed", argv[0], GRACE_S);
                kill(pid, SIGKILL);
                killed = true;
                continue;
            }
        }
        const int sig = sigtimedwait(&g_signals, NULL, &wait);
        if (sig == SIGTERM || sig == SIGINT || sig == SIGHUP) {
            if (!g_ending) {
                g_ending = true;
                clock_gettime(CLOCK_MONOTONIC, &kill_at);
                kill_at.tv_sec += GRACE_S;
            }
            kill(pid, SIGTERM);
        }
    }
}

/* SIGTERM came while no child ran. */
static bool ending(void)
{
    sigset_t pending;
    if (!g_ending && sigpending(&pending) == 0) {
        g_ending = sigismember(&pending, SIGTERM) || sigismember(&pending, SIGINT) || sigismember(&pending, SIGHUP);
    }
    return g_ending;
}

static int run_app(const char *mode, const char *disc)
{
    char *stale = str("%s/next.args", g_run);
    unlink(stale);
    free(stale);
    return run(java_args(mode, disc).v);
}

/* The game in next.args; its wait status, or -1: there is none. */
static int run_game(void)
{
    const Args a = game_args();
    if (a.n < 3) {                      /* the disc and the hard disk at least */
        say("the app asked for a game without naming one");
        return -1;
    }
    return run(a.v);
}

static bool ended_with(int status, int code)
{
    return status >= 0 && WIFEXITED(status) && WEXITSTATUS(status) == code;
}

static void say_crash(const char *what, int status)
{
    if (status >= 0 && WIFSIGNALED(status)) {
        say("%s: signal %d (%s)", what, WTERMSIG(status), strsignal(WTERMSIG(status)));
    } else if (status >= 0) {
        say("%s: exit code %d", what, WEXITSTATUS(status));
    }
}

static int play(const char *disc)
{
    int status = run_app("prepare", disc);
    if (ending()) {
        return 0;
    }
    if (!ended_with(status, RUN_GAME)) {
        say_crash("preparing the game failed", status);
        return WIFSIGNALED(status) ? EXIT_CRASH : EXIT_NOT_STARTED;
    }
    status = run_game();
    if (ending() || ended_with(status, 0)) {
        return 0;
    }
    say_crash("the game failed", status);
    return status < 0 || ended_with(status, 1) || ended_with(status, NOT_EXECUTED) ? EXIT_NOT_STARTED : EXIT_CRASH;
}

static int library(void)
{
    for (;;) {
        int status = run_app("library", NULL);
        if (ending() || ended_with(status, 0)) {
            return 0;
        }
        if (!ended_with(status, RUN_GAME)) {
            say_crash("the library failed", status);
            return EXIT_CRASH;
        }
        status = run_game();
        if (ending()) {
            return 0;
        }
        if (!ended_with(status, 0)) {
            say_crash("the game failed", status);       /* the library is back all the same */
        }
    }
}

static const char k_help[] =
    "hakux                 the library\n"
    "hakux <disc image>    this game, then the program ends\n"
    "hakux dash            the dashboard, then the program ends\n"
    "hakux --version\n"
    "\n"
    "Exit codes: 0 a normal end, 3 the game did not start, 4 another hakux runs,\n"
    "70 a program crashed.\n";

int main(int argc, char *argv[])
{
    if (!find_app()) {
        say("can't find its own folder");
        return EXIT_NOT_STARTED;
    }
    int first = 1;
    if (argc > 1 && !strcmp(argv[1], "--")) {
        first = 2;
    } else if (argc == 2 && !strcmp(argv[1], "--help")) {
        fputs(k_help, stdout);
        return 0;
    } else if (argc == 2 && !strcmp(argv[1], "--version")) {
        char *path = str("%s/share/hakux/VERSION", g_app);
        char *text = read_file(path, 4096, NULL);
        fputs(text ? text : "hakuX (no VERSION file)\n", stdout);
        return 0;
    } else if (argc > 1 && argv[1][0] == '-') {
        fprintf(stderr, "hakux: unknown option %s\n%s", argv[1], k_help);
        return EXIT_NOT_STARTED;
    }
    if (argc - first > 1) {
        fprintf(stderr, "hakux: one game at a time\n%s", k_help);
        return EXIT_NOT_STARTED;
    }
    const char *disc = first < argc ? argv[first] : NULL;
    if (disc && strcmp(disc, "dash")) {
        char *full = realpath(disc, NULL);      /* the disc's "URI" is its absolute path */
        if (!full || access(full, R_OK) != 0) {
            say("%s: %s", disc, strerror(errno));
            return EXIT_NOT_STARTED;
        }
        disc = full;
    }

    find_home();
    if (!lock()) {
        say("hakuX runs already");
        return EXIT_RUNNING;
    }

    /* Blocked here and waited for in run(), so that none is lost between two children. */
    sigemptyset(&g_signals);
    sigaddset(&g_signals, SIGTERM);
    sigaddset(&g_signals, SIGINT);
    sigaddset(&g_signals, SIGHUP);
    sigaddset(&g_signals, SIGCHLD);
    sigprocmask(SIG_BLOCK, &g_signals, &g_old_mask);
    signal(SIGCHLD, SIG_DFL);           /* an ignored one, inherited, would lose the exit codes */

    return disc ? play(disc) : library();
}
