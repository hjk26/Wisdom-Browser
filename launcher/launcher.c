/* Wisdom launcher: one small program that carries the browser inside it.
 *
 * On start it (1) unpacks the browser into ~/.cache/wisdom-runtime (once per version),
 * (2) checks that GTK 4 / WebKitGTK 6 and friends are installed, (3) if not, works out which package
 * manager this distro uses, tells the person how much it will download and how much disk space it
 * needs, asks permission, installs through the system's own password prompt (pkexec/sudo) and
 * (4) starts the browser. It uses only libc, so it starts even when GTK is missing.
 * The password is never seen by Wisdom: it goes to polkit/sudo.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dlfcn.h>
#include <ctype.h>
#include <signal.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/wait.h>

#define MAGIC "WISDOMPK"
struct trailer { char build[16]; unsigned long long size; char magic[8]; };

static const char* LIBS[] = {"libgtk-4.so.1", "libwebkitgtk-6.0.so.4", "libjavascriptcoregtk-6.0.so.1", "libsecret-1.so.0", "libsoup-3.0.so.0", NULL};
static const char* NAMES[] = {"GTK 4", "WebKitGTK 6", "JavaScriptCore (part of WebKitGTK)", "libsecret (keyring)", "libsoup 3", NULL};

static char g_self[4096], g_real[8300], g_cache[4096];

/* ---------------------------------------------------------------- helpers */
static int have_cmd(const char* c) {
  const char* p = getenv("PATH"); if (!p) p = "/usr/bin:/bin";
  char buf[4096]; const char* s = p;
  while (*s) {
    const char* e = strchr(s, ':'); size_t n = e ? (size_t)(e - s) : strlen(s);
    if (n && n < sizeof buf - 64) { snprintf(buf, sizeof buf, "%.*s/%s", (int)n, s, c); if (access(buf, X_OK) == 0) return 1; }
    if (!e) break;
    s = e + 1;
  }
  return 0;
}
static int run(char* const argv[]) {
  pid_t p = fork(); if (p < 0) return -1;
  if (p == 0) { execvp(argv[0], argv); _exit(127); }
  int st = 0; waitpid(p, &st, 0); return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
static char* capture(const char* cmd) {            /* stdout+stderr of a shell command, malloc'd */
  FILE* f = popen(cmd, "r"); if (!f) return NULL;
  size_t cap = 8192, len = 0; char* b = malloc(cap);
  size_t n; while ((n = fread(b + len, 1, cap - len - 1, f)) > 0) { len += n; if (len + 1 >= cap) { cap *= 2; b = realloc(b, cap); } }
  b[len] = 0; pclose(f); return b;
}
static void mkdirs(const char* path) {
  char t[4096]; snprintf(t, sizeof t, "%s", path);
  for (char* p = t + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(t, 0755); *p = '/'; }
  mkdir(t, 0755);
}
static const char* home(void) { const char* h = getenv("HOME"); return h && *h ? h : "/tmp"; }

/* ---------------------------------------------------------------- payload */
static int read_trailer(struct trailer* t) {
  int fd = open("/proc/self/exe", O_RDONLY); if (fd < 0) return 0;
  off_t end = lseek(fd, 0, SEEK_END);
  int ok = end > (off_t)sizeof *t && pread(fd, t, sizeof *t, end - (off_t)sizeof *t) == (ssize_t)sizeof *t && memcmp(t->magic, MAGIC, 8) == 0;
  close(fd); return ok;
}

static int prepare_browser(void) {
  ssize_t n = readlink("/proc/self/exe", g_self, sizeof g_self - 1); if (n < 0) return 0; g_self[n] = 0;
  const char* xc = getenv("XDG_CACHE_HOME");
  if (xc && *xc) snprintf(g_cache, sizeof g_cache, "%s/wisdom-runtime", xc); else snprintf(g_cache, sizeof g_cache, "%s/.cache/wisdom-runtime", home());
  struct trailer t;
  if (!read_trailer(&t)) {                              /* development layout: browser binary next to the launcher */
    char* slash = strrchr(g_self, '/'); if (!slash) return 0;
    snprintf(g_real, sizeof g_real, "%.*s/wisdom-browser", (int)(slash - g_self), g_self);
    return access(g_real, X_OK) == 0;
  }
  char build[17]; memcpy(build, t.build, 16); build[16] = 0;
  snprintf(g_real, sizeof g_real, "%s/wisdom-%s", g_cache, build);
  struct stat st;
  if (stat(g_real, &st) == 0 && (unsigned long long)st.st_size == t.size && (st.st_mode & 0100)) return 1;
  mkdirs(g_cache); chmod(g_cache, 0700);
  int in = open("/proc/self/exe", O_RDONLY); if (in < 0) return 0;
  off_t end = lseek(in, 0, SEEK_END);
  off_t start = end - (off_t)sizeof t - (off_t)t.size; if (start < 0) { close(in); return 0; }
  char tmp[8400]; snprintf(tmp, sizeof tmp, "%s.%d.tmp", g_real, (int)getpid());
  int out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0700); if (out < 0) { close(in); return 0; }
  char buf[65536]; unsigned long long left = t.size; off_t pos = start; int ok = 1;
  while (left) {
    ssize_t r = pread(in, buf, left < sizeof buf ? (size_t)left : sizeof buf, pos); if (r <= 0) { ok = 0; break; }
    if (write(out, buf, (size_t)r) != r) { ok = 0; break; }
    left -= (unsigned long long)r; pos += r;
  }
  close(in); if (close(out) != 0) ok = 0;
  if (!ok || rename(tmp, g_real) != 0) { unlink(tmp); return 0; }
  /* drop older unpacked versions */
  DIR* d = opendir(g_cache);
  if (d) { struct dirent* e; while ((e = readdir(d))) if (!strncmp(e->d_name, "wisdom-", 7) && strstr(g_real, e->d_name) == NULL) { char old[8400]; snprintf(old, sizeof old, "%s/%s", g_cache, e->d_name); unlink(old); } closedir(d); }
  return 1;
}

/* ---------------------------------------------------------------- dependency check */
static int check_deps(int missing[8]) {
  int count = 0; const char* fake = getenv("WISDOM_FAKE_MISSING");
  for (int i = 0; LIBS[i]; i++) {
    int absent = 0;
    if (fake && strstr(fake, LIBS[i])) absent = 1;
    else { void* h = dlopen(LIBS[i], RTLD_LAZY | RTLD_LOCAL); if (!h) absent = 1; else dlclose(h); }
    if (absent) missing[count++] = i;
  }
  return count;
}

/* ---------------------------------------------------------------- distro */
enum Pm { PM_NONE, PM_APT, PM_DNF, PM_PACMAN, PM_ZYPPER };
static const char* PM_NAME[] = {"", "apt", "dnf", "pacman", "zypper"};
static char g_distro[128] = "this Linux system";

static enum Pm detect_pm(void) {
  FILE* f = fopen("/etc/os-release", "r");
  if (f) {
    char line[256];
    while (fgets(line, sizeof line, f)) if (!strncmp(line, "PRETTY_NAME=", 12)) {
      char* v = line + 12; if (*v == '"') v++; size_t n = strcspn(v, "\"\n"); v[n] = 0; snprintf(g_distro, sizeof g_distro, "%s", v);
    }
    fclose(f);
  }
  if (have_cmd("apt-get")) return PM_APT;
  if (have_cmd("dnf")) return PM_DNF;
  if (have_cmd("pacman")) return PM_PACMAN;
  if (have_cmd("zypper")) return PM_ZYPPER;
  return PM_NONE;
}
static const char* packages(enum Pm pm) {
  const char* o = getenv("WISDOM_TEST_PKGS"); if (o && *o) return o;
  switch (pm) {
    case PM_APT: return "libgtk-4-1 libwebkitgtk-6.0-4 libsecret-1-0 libsoup-3.0-0 gstreamer1.0-plugins-good";
    case PM_DNF: return "gtk4 webkitgtk6.0 libsecret libsoup3 gstreamer1-plugins-good";
    case PM_PACMAN: return "gtk4 webkitgtk-6.0 libsecret libsoup3 gst-plugins-good";
    case PM_ZYPPER: return "libgtk-4-1 libwebkitgtk-6_0-4 libsecret-1-0 libsoup-3_0-0 gstreamer-plugins-good";
    default: return "";
  }
}

/* "key 12.3 MB" -> bytes. Returns <0 when the key is absent. */
static double find_size(const char* text, const char* key) {
  const char* p = strstr(text, key); if (!p) return -1;
  p += strlen(key); while (*p && !isdigit((unsigned char)*p)) { if (*p == '\n') return -1; p++; }
  double v = 0; int frac = 0; double scale = 1;
  for (; *p && (isdigit((unsigned char)*p) || *p == ',' || *p == '.'); p++) {
    if (*p == ',') continue;
    if (*p == '.') { frac = 1; continue; }
    if (frac) { scale /= 10; v += (*p - '0') * scale; } else v = v * 10 + (*p - '0');
  }
  while (*p == ' ') p++;
  double mul = 1; char u = (char)toupper((unsigned char)*p); int bin = (p[1] == 'i');
  if (u == 'K') mul = bin ? 1024.0 : 1000.0; else if (u == 'M') mul = bin ? 1048576.0 : 1e6; else if (u == 'G') mul = bin ? 1073741824.0 : 1e9;
  return v * mul;
}

/* Asks the package manager (without root, as a simulation) what installing would cost. */
static int query_sizes(enum Pm pm, const char* pkgs, double* dl, double* disk, int* needUpdate) {
  char cmd[2048]; *dl = *disk = -1; *needUpdate = 0;
  switch (pm) {
    case PM_APT: snprintf(cmd, sizeof cmd, "LC_ALL=C apt-get -s -y --no-install-recommends install %s 2>&1", pkgs); break;
    case PM_DNF: snprintf(cmd, sizeof cmd, "LC_ALL=C dnf -y --assumeno install %s 2>&1", pkgs); break;
    case PM_PACMAN: snprintf(cmd, sizeof cmd, "LC_ALL=C pacman -Sp --needed --print-format '%%s %%m' %s 2>&1", pkgs); break;
    case PM_ZYPPER: snprintf(cmd, sizeof cmd, "LC_ALL=C zypper --non-interactive --no-refresh install --dry-run %s 2>&1", pkgs); break;
    default: return 0;
  }
  char* out = capture(cmd); if (!out) return 0;
  if (pm == PM_APT) {
    /* apt-get -s prints no sizes, so: download size from --print-uris, disk size from the candidates' Installed-Size */
    if (strstr(out, "Unable to locate package") || strstr(out, "E: ")) *needUpdate = 1;
    else {
      char c2[2048]; snprintf(c2, sizeof c2, "LC_ALL=C apt-get install --print-uris -y --no-install-recommends %s 2>/dev/null | awk '/^'\\''/{s+=$3} END{printf \"%%.0f\", s+0}'", pkgs);
      char* o2 = capture(c2); *dl = o2 ? atof(o2) : 0; free(o2);
      snprintf(c2, sizeof c2, "LC_ALL=C apt-get -s -y --no-install-recommends install %s 2>/dev/null | awk '/^Inst /{print $2}' | xargs -r apt-cache show --no-all-versions 2>/dev/null | awk '/^Installed-Size:/{s+=$2} END{printf \"%%.0f\", s*1024}'", pkgs);
      o2 = capture(c2); *disk = o2 ? atof(o2) : 0; free(o2);
    }
  } else if (pm == PM_DNF) {
    *dl = find_size(out, "Total download size: "); if (*dl < 0) *dl = find_size(out, "Need to download ");
    *disk = find_size(out, "Installed size: "); if (*disk < 0) *disk = find_size(out, "After this operation, ");
  } else if (pm == PM_ZYPPER) {
    *dl = find_size(out, "Overall download size: "); *disk = find_size(out, "additional ");
  } else {
    double a = 0, b = 0; int n = 0; char* line = strtok(out, "\n");
    while (line) { double x, y; if (sscanf(line, "%lf %lf", &x, &y) == 2) { a += x; b += y; n++; } line = strtok(NULL, "\n"); }
    if (n) { *dl = a; *disk = b; }
  }
  free(out); return 1;
}

static void fmt_size(double b, char* out, size_t n) {
  if (b < 0) snprintf(out, n, "unknown (your package manager will show it)");
  else if (b < 1e6) snprintf(out, n, "under 1 MB");
  else if (b < 1e9) snprintf(out, n, "about %.0f MB", b / 1e6);
  else snprintf(out, n, "about %.1f GB", b / 1e9);
}

/* ---------------------------------------------------------------- dialogs */
enum Ui { UI_NONE, UI_ZENITY, UI_KDIALOG, UI_TTY };
static enum Ui pick_ui(void) {
  int gui = getenv("DISPLAY") || getenv("WAYLAND_DISPLAY");
  if (getenv("WISDOM_UI_TTY") && isatty(0)) return UI_TTY;
  if (gui && have_cmd("zenity")) return UI_ZENITY;
  if (gui && have_cmd("kdialog")) return UI_KDIALOG;
  if (isatty(0)) return UI_TTY;
  return UI_NONE;
}
static void markup_escape(const char* s, char* out, size_t n) {
  size_t j = 0;
  for (; *s && j + 8 < n; s++) {
    if (*s == '&') { memcpy(out + j, "&amp;", 5); j += 5; } else if (*s == '<') { memcpy(out + j, "&lt;", 4); j += 4; }
    else if (*s == '>') { memcpy(out + j, "&gt;", 4); j += 4; } else out[j++] = *s;
  }
  out[j] = 0;
}
/* yes/no question. returns 1 for yes. */
static int ask(enum Ui ui, const char* text, const char* yes, const char* no) {
  if (ui == UI_ZENITY) {
    char esc[6000]; markup_escape(text, esc, sizeof esc);
    char* a[] = {"zenity", "--question", "--title=Wisdom setup", "--width=460", "--no-wrap", NULL, NULL, NULL, NULL};
    char t[6100], y[80], nn[80]; snprintf(t, sizeof t, "--text=%s", esc); snprintf(y, sizeof y, "--ok-label=%s", yes); snprintf(nn, sizeof nn, "--cancel-label=%s", no);
    a[5] = t; a[6] = y; a[7] = nn; return run(a) == 0;
  }
  if (ui == UI_KDIALOG) { char* a[] = {"kdialog", "--title", "Wisdom setup", "--yes-label", (char*)yes, "--no-label", (char*)no, "--yesno", (char*)text, NULL}; return run(a) == 0; }
  printf("\n%s\n\n[y/N] ", text); (void)yes; fflush(stdout);
  char ln[16]; if (!fgets(ln, sizeof ln, stdin)) return 0; return ln[0] == 'y' || ln[0] == 'Y';
}
static void tell(enum Ui ui, const char* text) {
  if (ui == UI_ZENITY) { char esc[6000]; markup_escape(text, esc, sizeof esc); char t[6100]; snprintf(t, sizeof t, "--text=%s", esc); char* a[] = {"zenity", "--info", "--title=Wisdom setup", "--width=420", "--no-wrap", t, NULL}; run(a); }
  else if (ui == UI_KDIALOG) { char* a[] = {"kdialog", "--title", "Wisdom setup", "--msgbox", (char*)text, NULL}; run(a); }
  else fprintf(stderr, "\n%s\n", text);
}

/* ---------------------------------------------------------------- install */
static int install(enum Pm pm, const char* pkgs, int withUpdate, enum Ui ui) {
  char cmd[2048], inner[1800];
  switch (pm) {
    case PM_APT:
      if (withUpdate) snprintf(inner, sizeof inner, "apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends %s", pkgs);
      else snprintf(inner, sizeof inner, "DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends %s", pkgs);
      break;
    case PM_DNF: snprintf(inner, sizeof inner, "dnf install -y %s", pkgs); break;
    case PM_PACMAN: snprintf(inner, sizeof inner, "pacman -S --needed --noconfirm %s", pkgs); break;
    case PM_ZYPPER: snprintf(inner, sizeof inner, "zypper --non-interactive install %s", pkgs); break;
    default: return 0;
  }
  int graphical = getenv("DISPLAY") || getenv("WAYLAND_DISPLAY") ? 1 : 0;
  const char* elev = geteuid() == 0 ? "" : (graphical && have_cmd("pkexec")) ? "pkexec " : have_cmd("sudo") ? "sudo " : NULL;
  if (!elev) return 0;
  snprintf(cmd, sizeof cmd, "%ssh -c '%s'", elev, inner);
  if (getenv("WISDOM_DRY_RUN")) { printf("[dry run] would run: %s\n", cmd); return 1; }
  pid_t prog = 0;
  if (ui == UI_ZENITY) {
    prog = fork(); if (prog == 0) { execlp("zenity", "zenity", "--progress", "--pulsate", "--no-cancel", "--auto-close", "--title=Wisdom setup", "--width=420",
      "--text=Installing the libraries Wisdom needs…\nYour system will ask for your password.", (char*)NULL); _exit(127); }
  } else if (ui == UI_KDIALOG) { char* a[] = {"kdialog", "--passivepopup", "Installing the libraries Wisdom needs. Your system will ask for your password.", "20", NULL}; run(a); }
  else printf("\nInstalling (you may be asked for your password)...\n\n");
  int rc = system(cmd);
  if (prog > 0) { kill(prog, SIGTERM); waitpid(prog, NULL, 0); }
  return rc == 0;
}

/* ---------------------------------------------------------------- setup flow */
static int setup_flow(int* missing, int nmiss, enum Ui ui) {
  enum Pm pm = detect_pm();
  char names[600] = ""; for (int i = 0; i < nmiss; i++) { strcat(names, "  - "); strcat(names, NAMES[missing[i]]); strcat(names, "\n"); }
  char text[4000];
  if (pm == PM_NONE) {
    snprintf(text, sizeof text, "Wisdom needs these libraries, which are not installed on %s:\n\n%s\nI could not find a supported package manager (apt, dnf, pacman or zypper). "
      "Please install GTK 4 and WebKitGTK 6 (GTK 4 version, \"webkitgtk-6.0\") with your distribution's tools, then start Wisdom again.", g_distro, names);
    tell(ui, text); return 0;
  }
  const char* pkgs = packages(pm); double dl, disk; int needUpdate;
  query_sizes(pm, pkgs, &dl, &disk, &needUpdate);
  char sdl[80], sdisk[80]; fmt_size(dl, sdl, sizeof sdl); fmt_size(disk, sdisk, sizeof sdisk);
  char extra[300] = "";
  if (needUpdate) snprintf(extra, sizeof extra, "\nYour package lists look out of date, so they will be refreshed first (a few extra MB).\n");
  snprintf(text, sizeof text,
    "Welcome to Wisdom. First, a few system libraries are needed that are not installed on %s:\n\n%s\n"
    "Package manager: %s\nDownload: %s\nDisk space: %s\n%s\n"
    "Installing needs administrator permission. Your system will ask for your password; Wisdom never sees it.\n\nInstall them now?",
    g_distro, names, PM_NAME[pm], sdl, sdisk, extra);
  if (!ask(ui, text, "Install", "Not now")) return 0;
  if (!install(pm, pkgs, needUpdate, ui)) {
    tell(ui, "The installation did not finish (it was cancelled or failed). You can start Wisdom again to retry, or install the packages yourself:\n\n  GTK 4 and WebKitGTK 6 (\"webkitgtk-6.0\")");
    return 0;
  }
  return 1;
}

/* ---------------------------------------------------------------- desktop integration */
static const char* DESKTOP =
  "[Desktop Entry]\nName=Wisdom\nGenericName=Web Browser\nComment=A fast, private, memory-light web browser\nExec=%s %%U\nIcon=app.wisdom.Browser\nTerminal=false\n"
  "Type=Application\nCategories=Network;WebBrowser;\nMimeType=text/html;application/xhtml+xml;x-scheme-handler/http;x-scheme-handler/https;\nStartupWMClass=app.wisdom.Browser\n"
  "Actions=new-private-window;\n\n[Desktop Action new-private-window]\nName=New Private Window\nExec=%s --private\n";
static const char* ICON =
  "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 128 128\"> <defs> <linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\"><stop offset=\"0\" stop-color=\"#0f6b6b\"/><stop offset=\"1\" stop-color=\"#0a2540\"/></linearGradient> <radialGradient id=\"glow\" cx=\".5\" cy=\".4\" r=\".6\"><stop offset=\"0\" stop-color=\"#3fd0b8\" stop-opacity=\".45\"/><stop offset=\"1\" stop-color=\"#3fd0b8\" stop-opacity=\"0\"/></radialGradient> <linearGradient id=\"leaf\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\"><stop offset=\"0\" stop-color=\"#ffe27a\"/><stop offset=\"1\" stop-color=\"#f4a62a\"/></linearGradient> </defs> <rect width=\"128\" height=\"128\" rx=\"28\" fill=\"url(#bg)\"/><rect width=\"128\" height=\"128\" rx=\"28\" fill=\"url(#glow)\"/> <path d=\"M64.0 105.0 L12.4 53.9 L13.2 53.4 L14.1 52.8 L14.9 52.3 L15.7 51.7 L16.5 51.2 L17.3 50.7 L18.2 50.2 L19.0 49.7 L19.8 49.3 L20.7 48.8 L21.5 48.3 L22.3 47.9 L23.1 47.4 L24.0 47.0 L24.8 46.5 L25.6 46.1 L26.4 45.6 L27.2 45.1 L28.0 44.7 L28.8 44.2 L29.6 43.8 L30.4 43.3 L31.2 42.9 L32.0 42.4 L32.8 41.9 L33.6 41.4 L34.4 41.0 L35.2 40.5 L36.0 40.0 L36.8 39.5 L37.6 39.0 L38.4 38.5 L39.3 38.1 L40.1 37.6 L40.9 37.1 L41.7 36.6 L42.6 36.2 L43.4 35.7 L44.3 35.3 L45.2 34.8 L46.0 34.5 L47.0 34.1 L47.9 33.9 L48.8 33.7 L49.8 33.7 L50.8 33.9 L51.8 34.2 L52.9 34.9 L54.0 35.9 L55.1 37.3 L56.2 39.0 L57.3 41.1 L58.4 43.5 L59.4 46.1 L60.4 48.7 L61.2 51.2 L62.0 53.4 L62.7 55.1 L63.4 56.2 L64.0 56.6 L64.6 56.2 L65.3 55.1 L66.0 53.4 L66.8 51.2 L67.6 48.7 L68.6 46.1 L69.6 43.5 L70.7 41.1 L71.8 39.0 L72.9 37.3 L74.0 35.9 L75.1 34.9 L76.2 34.2 L77.2 33.9 L78.2 33.7 L79.2 33.7 L80.1 33.9 L81.0 34.1 L82.0 34.5 L82.8 34.8 L83.7 35.3 L84.6 35.7 L85.4 36.2 L86.3 36.6 L87.1 37.1 L87.9 37.6 L88.7 38.1 L89.6 38.5 L90.4 39.0 L91.2 39.5 L92.0 40.0 L92.8 40.5 L93.6 41.0 L94.4 41.4 L95.2 41.9 L96.0 42.4 L96.8 42.9 L97.6 43.3 L98.4 43.8 L99.2 44.2 L100.0 44.7 L100.8 45.1 L101.6 45.6 L102.4 46.1 L103.2 46.5 L104.0 47.0 L104.9 47.4 L105.7 47.9 L106.5 48.3 L107.3 48.8 L108.2 49.3 L109.0 49.7 L109.8 50.2 L110.7 50.7 L111.5 51.2 L112.3 51.7 L113.1 52.3 L113.9 52.8 L114.8 53.4 L115.6 53.9 Z\" fill=\"url(#leaf)\" stroke=\"#ffe9a0\" stroke-width=\"1.5\" stroke-linejoin=\"round\"/> <path d=\"M55.9 93.2 L21.6 56.1 M57.0 92.2 L28.4 52.2 M58.3 91.5 L35.0 48.5 M59.6 90.8 L41.5 44.6 M61.0 90.4 L48.5 41.0 M62.5 90.1 L56.9 45.2 M64.0 90.0 L64.0 61.1 M65.5 90.1 L71.1 45.2 M67.0 90.4 L79.5 41.0 M68.4 90.8 L86.5 44.6 M69.7 91.5 L93.0 48.5 M71.0 92.2 L99.6 52.2 M72.1 93.2 L106.4 56.1 \" stroke=\"#b86e0c\" stroke-opacity=\".55\" stroke-width=\"1.8\" stroke-linecap=\"round\" fill=\"none\"/> <path d=\"M64 100 Q64 110 60 118\" stroke=\"#f4a62a\" stroke-width=\"4.5\" stroke-linecap=\"round\" fill=\"none\"/> </svg>\n";

static int copy_file(const char* from, const char* to, mode_t mode) {
  int in = open(from, O_RDONLY); if (in < 0) return 0;
  unlink(to); int out = open(to, O_WRONLY | O_CREAT | O_TRUNC, mode); if (out < 0) { close(in); return 0; }
  char buf[65536]; ssize_t n; int ok = 1; while ((n = read(in, buf, sizeof buf)) > 0) if (write(out, buf, (size_t)n) != n) { ok = 0; break; }
  close(in); close(out); return ok;
}
static int integrate(void) {
  char bin[4400], apps[4400], icons[4400], path[4500];
  snprintf(bin, sizeof bin, "%s/.local/bin", home()); snprintf(apps, sizeof apps, "%s/.local/share/applications", home());
  snprintf(icons, sizeof icons, "%s/.local/share/icons/hicolor/scalable/apps", home());
  mkdirs(bin); mkdirs(apps); mkdirs(icons);
  snprintf(path, sizeof path, "%s/wisdom", bin);
  if (strcmp(path, g_self) != 0 && !copy_file(g_self, path, 0755)) { fprintf(stderr, "Could not copy Wisdom to %s\n", path); return 1; }
  char file[4600]; snprintf(file, sizeof file, "%s/app.wisdom.Browser.desktop", apps);
  FILE* f = fopen(file, "w"); if (!f) return 1; fprintf(f, DESKTOP, path, path); fclose(f);
  snprintf(file, sizeof file, "%s/app.wisdom.Browser.svg", icons);
  f = fopen(file, "w"); if (f) { fputs(ICON, f); fclose(f); }
  char* u[] = {"update-desktop-database", apps, NULL}; if (have_cmd("update-desktop-database")) run(u);
  printf("Installed for this user: %s\nWisdom now appears in your applications menu.\n", path);
  return 0;
}

/* ---------------------------------------------------------------- main */
static int terminal_setup(char* self) {   /* open a terminal that runs our --setup-tty */
  struct { const char* cmd; const char* flag; } t[] = {{"x-terminal-emulator", "-e"}, {"gnome-terminal", "--"}, {"konsole", "-e"}, {"xfce4-terminal", "-x"}, {"kitty", ""}, {"alacritty", "-e"}, {"xterm", "-e"}, {NULL, NULL}};
  for (int i = 0; t[i].cmd; i++) if (have_cmd(t[i].cmd)) {
    char* a[8]; int n = 0; a[n++] = (char*)t[i].cmd; if (*t[i].flag) a[n++] = (char*)t[i].flag; a[n++] = self; a[n++] = "--setup-tty"; a[n] = NULL;
    run(a); return 1;
  }
  return 0;
}

int main(int argc, char** argv) {
  if (!prepare_browser()) { fprintf(stderr, "wisdom: could not unpack the browser (is %s writable?)\n", g_cache); return 1; }
  if (argc > 1 && !strcmp(argv[1], "--install")) return integrate();
  int forceTty = argc > 1 && !strcmp(argv[1], "--setup-tty");
  int checkOnly = argc > 1 && !strcmp(argv[1], "--check-deps");
  int missing[8]; int nmiss = check_deps(missing);
  if (checkOnly) { for (int i = 0; i < nmiss; i++) printf("missing: %s\n", NAMES[missing[i]]); if (!nmiss) puts("all libraries present"); return nmiss ? 1 : 0; }

  if (nmiss) {
    enum Ui ui = forceTty ? UI_TTY : pick_ui();
    if (ui == UI_NONE) {
      if (terminal_setup(g_self)) { nmiss = check_deps(missing); }
      else { fprintf(stderr, "wisdom: GTK 4 and WebKitGTK 6 are not installed and there is no way to ask you here. Run this from a terminal, or install them with your package manager.\n"); return 1; }
    } else if (setup_flow(missing, nmiss, ui)) nmiss = check_deps(missing);
    if (forceTty) return nmiss ? 1 : 0;
    if (nmiss) return 1;
  } else if (forceTty) return 0;

  /* first run of this version: make sure the installed WebKitGTK is new enough for the browser */
  char mark[8400]; snprintf(mark, sizeof mark, "%s.verified", g_real);
  if (access(mark, F_OK) != 0) {
    char cmd[8400]; snprintf(cmd, sizeof cmd, "'%s' --version 2>&1", g_real);
    char* out = capture(cmd);
    if (!out || !strstr(out, "Wisdom")) {
      enum Ui ui = pick_ui(); char text[3000];
      snprintf(text, sizeof text, "Wisdom could not start with the libraries installed here. Your WebKitGTK may be too old (version 2.44 or newer is needed).\n\nDetails:\n%.1200s", out ? out : "(no output)");
      tell(ui == UI_NONE ? UI_TTY : ui, text); free(out); return 1;
    }
    free(out); int fd = open(mark, O_WRONLY | O_CREAT, 0600); if (fd >= 0) close(fd);
  }
  argv[0] = "wisdom"; execv(g_real, argv);
  fprintf(stderr, "wisdom: could not start %s: %s\n", g_real, strerror(errno)); return 1;
}
