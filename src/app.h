// Wisdom browser core: declarations.
#pragma once
#include <gtk/gtk.h>
#include <webkit/webkit.h>
#include <jsc/jsc.h>
#include <set>
#include <memory>
#include <functional>
#include "wisdom.h"
#include "pages.h"
#include "shield.h"
#include "vault.h"
#include "scripts.h"

namespace W {

// ---- signal helper: conn<ReturnType, ArgTypes...>(obj, "signal", lambda(ArgTypes...)) ----
template <class R, class F, class... A> struct Tramp {
  static R call(gpointer, A... a, gpointer d) { return (*(F*)d)(a...); }
};
template <class R, class... A, class F> guint conn(gpointer obj, const char* sig, F f) {
  F* p = new F(std::move(f));
  return g_signal_connect_data(obj, sig, G_CALLBACK((Tramp<R, F, A...>::call)), p,
                               [](gpointer d, GClosure*) { delete (F*)d; }, (GConnectFlags)0);
}

struct Browser;

struct Tab {
  int id = 0;
  std::string url, title, favHost;
  bool pinned = false, priv = false, keepAwake = false, loading = false, audible = false, muted = false, asleep = false;
  int space = 0;
  int splitWith = 0;            // id of the partner tab (0 = none); the lower id owns the paned
  double progress = 0;
  time_t lastActive = 0;
  std::string upgradedFrom;     // http URL we replaced by https (for fallback)
  bool loginSeen = false;
  GTlsCertificate* badCert = nullptr; std::string badCertHost;
  WebKitWebView* wv = nullptr;
  WebKitUserContentManager* ucm = nullptr;
  GBytes* state = nullptr;      // serialized session state while asleep
  GtkWidget *page = nullptr, *row = nullptr, *rev = nullptr, *icon = nullptr, *label = nullptr, *audio = nullptr, *closeBtn = nullptr;
  bool inFlow = false;          // row currently in the pinned container
  bool splitOwner = false;      // owns the GtkPaned of a split pair
  GtkWidget* paned = nullptr;
  std::string badUrl;           // set while the TLS-error page is showing
};

struct Closed { std::string url, title; int space; bool pinned; };
struct Dl { int id; WebKitDownload* d = nullptr; std::string name, url, host, path; bool done = false, failed = false; long received = 0, total = 0; double progress = 0; };
struct Act { std::string name, label, def; std::function<void()> fn; };

struct Browser {
  GtkApplication* app = nullptr;
  GtkWidget *win = nullptr, *header = nullptr, *addr = nullptr, *btnBack = nullptr, *btnFwd = nullptr, *btnReload = nullptr,
            *btnShield = nullptr, *btnStar = nullptr, *btnDl = nullptr, *btnSide = nullptr, *btnMenu = nullptr;
  GtkWidget *body = nullptr, *overlay = nullptr, *sideRev = nullptr, *sidebar = nullptr, *pinnedBox = nullptr, *tabsBox = nullptr, *tabsScroll = nullptr,
            *spaceBar = nullptr, *newTabBtn = nullptr, *content = nullptr, *stack = nullptr, *barBox = nullptr, *bmBar = nullptr,
            *findBar = nullptr, *findRev = nullptr, *findEntry = nullptr, *findCount = nullptr, *hoverStrip = nullptr, *pinnedFlow = nullptr;
  GtkWidget *sugPop = nullptr, *sugList = nullptr, *switcher = nullptr, *switcherEntry = nullptr, *switcherList = nullptr;
  GtkCssProvider *css = nullptr;
  GtkSettings* gtkSettings = nullptr; bool systemDark = false;

  WebKitNetworkSession *netNormal = nullptr, *netPrivate = nullptr;
  WebKitSettings* wset = nullptr;
  WebKitUserContentFilterStore* store = nullptr;
  WebKitUserContentFilter* filter = nullptr;
  bool filterReady = false, shuttingDown = false, layoutBuilt = false;
  std::string filterId;
  std::vector<std::function<void()>> afterFilter;

  std::vector<Tab*> tabs; int nextTab = 1; Tab* cur = nullptr; int space = 0;
  std::vector<int> lastInSpace;
  std::vector<int> mru;                      // most recently used tab ids, newest last
  std::vector<Closed> closed;
  std::vector<Dl*> dls; int nextDl = 1;
  std::set<std::string> httpOk;
  std::vector<std::unique_ptr<Act>> acts;
  std::map<std::string, std::string> accels;   // action -> accelerator string
  std::vector<std::pair<std::string, std::vector<std::string>>> pendingOpen;
  guint sleepTimer = 0;
  std::vector<std::string> popupHosts;
  bool suppressAddr = false, addrDeleting = false;
  std::string lastAddrText;
  std::vector<std::string> sugUrls; int sugSel = -1;
  std::string floatBase;
  GtkWidget* statusLbl = nullptr;
  GtkWidget *root = nullptr, *layoutRoot = nullptr, *sideFrame = nullptr, *pageOverlay = nullptr, *barScroll = nullptr;
  bool sideFolded = false;
  std::function<void()> detach;
  guint sugTimer = 0; unsigned sugGen = 0;
  void pickSuggestion(size_t i, bool inNewTab);
  void toggleSidebar();
  void cycleLayout();
  void goToIndex(int i);
  void buildMenu();
  void confirmQuit();
  bool addrEditing = false;
  void openFloat(const std::string& pageUrl, const std::string& src, double t, int w, int h, bool priv);

  // lifecycle
  void startup(GApplication* a);
  void activate();
  void openUrls(const std::vector<std::string>& urls);
  void quit();
  void buildWindow();
  void rebuildLayout();
  void applyCss();
  void applyTint();
  void pillKick();
  GtkWidget* sideInit(); void sideSync(); void sideRedraw(); void sideInvalidate();
  std::vector<std::pair<std::string, std::string>> S_spaces();
  GtkWidget* sideView = nullptr; bool sideCustom = false;
  GdkRectangle menuRect = {0, 0, 1, 1}; bool menuRectSet = false;
  void hint(const std::string& text);
  void shake(GtkWidget* w);
  void flyDownload();
  void installSpaceSwipe(GtkWidget* w);
  GtkWidget* hintLbl = nullptr; gint64 lastKey = 0;
  GtkWidget *tabsOv = nullptr, *pill = nullptr;
  void applyTheme();
  void applySettingsToWebKit();
  void applySettingChange(const std::string& key);
  void makeSessions();
  void resetPrivate();
  Tab* splitOwnerOf(Tab* t);
  void compileShield(std::function<void()> then = nullptr);
  void rebuildContentRules();           // style sheets + dynamic scripts for every tab
  void applyContent(WebKitUserContentManager* ucm, bool priv, int tabId);
  void saveSession();
  void loadSession();
  void tickSleep();
  void setupActions();
  void addAct(const char* name, const char* label, const char* def, std::function<void()> fn);
  void applyAccels();

  // tabs
  Tab* tabById(int id);
  Tab* newTab(const std::string& url, bool select = true, bool priv = false, int space = -1, bool pinned = false, bool afterCurrent = false);
  void closeTab(Tab* t, bool remember = true);
  void selectTab(Tab* t);
  void ensureView(Tab* t, WebKitWebView* related = nullptr);
  void sleepTab(Tab* t);
  void makeRow(Tab* t);
  void updateRow(Tab* t);
  void refreshSidebar();
  void refreshSpaces();
  void switchSpace(int i, int dir = 0);
  void moveTabBefore(Tab* t, Tab* before);
  void setPinned(Tab* t, bool p);
  void rowMenu(Tab* t, GtkWidget* at);
  void splitWith(Tab* a, Tab* b);
  void unsplit(Tab* t);
  std::vector<Tab*> inSpace();
  Tab* neighbor(Tab* t, int dir);
  void reopenClosed();
  void duplicate(Tab* t);

  // pages
  std::string currentUrl();
  void navigate(Tab* t, const std::string& input, bool shift = false);
  void go(const std::string& input, bool shift = false);
  std::string resolveInput(const std::string& in, bool shift, bool& isSearch);
  void connectView(Tab* t);
  WebKitWebView* makeView(Tab* t, WebKitWebView* related);
  void onUriChanged(Tab* t);
  void onLoadChanged(Tab* t, WebKitLoadEvent ev);
  bool onDecide(Tab* t, WebKitPolicyDecision* d, WebKitPolicyDecisionType type);
  void onMessage(Tab* t, JSCValue* v);
  void onPermission(Tab* t, WebKitPermissionRequest* r);
  void onContextMenu(Tab* t, WebKitContextMenu* m, WebKitHitTestResult* hit);
  void onFavicon(Tab* t);
  void onDownload(WebKitDownload* d, bool priv);
  void evalUi(Tab* t, const std::string& script, std::function<void(const std::string&)> cb = nullptr);
  void pickHide();
  void reader();
  void floatVideo();
  void openPeek(const std::string& url, bool priv);
  void showPlaying();
  void capture(bool full);
  void savePage();
  void printPage();
  void zoom(int dir);
  void toggleBookmark();
  void toggleShield();
  void showFind(bool show);
  void findNext(bool fwd);
  void openSwitcher();
  void updateSwitcher();
  void updateToolbar();
  void updateAddrText();
  void suggest(const std::string& text);
  void hideSuggestions();
  void updateBookmarksBar();
  void showBar(const std::string& msg, const std::vector<std::pair<std::string, std::function<void()>>>& buttons, const std::string& key = "");
  void clearBar(const std::string& key);
  void setupPasswordBars(Tab* t);
  void askLoginFill(Tab* t);
  std::string siteHost(Tab* t);
  void setSiteFlag(const std::string& host, const std::string& key, const J& v);
  std::string downloadDir();
  GtkWindow* parentWin() { return GTK_WINDOW(win); }
  void toast(const std::string& msg);
  void clearData(const std::string& what, std::function<void()> done = nullptr);
  void pickFile(const std::string& title, bool save, const std::string& name, std::function<void(const std::string&)> cb);
};

extern Browser* B;
void cacheFavicon(const std::string& host, GdkTexture* tex);
void apiCall(const std::string& cmd, const J& arg, std::function<void(J)> reply);
void registerSchemes();
std::string shortcutDefaultFor(const std::string& action);

}  // namespace W
