#include "shield.h"
#include "wisdom.h"
#include <cstring>
#include <set>
#include <algorithm>

namespace W {

// Well-known advertising, analytics and tracking domains, blocked when loaded as third-party.
static const char* kDomains[] = {
  // ad networks / exchanges
  "doubleclick.net","googlesyndication.com","googleadservices.com","adservice.google.com","pagead2.googlesyndication.com",
  "adsystem.com","adnxs.com","adsrvr.org","advertising.com","adform.net","adition.com","adtech.de","adtechus.com","openx.net",
  "pubmatic.com","rubiconproject.com","casalemedia.com","indexww.com","criteo.com","criteo.net","taboola.com","outbrain.com",
  "revcontent.com","mgid.com","zemanta.com","sharethrough.com","triplelift.com","33across.com","bidswitch.net","smartadserver.com",
  "teads.tv","yieldmo.com","gumgum.com","media.net","contextweb.com","lijit.com","sovrn.com","spotxchange.com","spotx.tv",
  "moatads.com","adsafeprotected.com","doubleverify.com","serving-sys.com","flashtalking.com","mathtag.com","turn.com",
  "tapad.com","bluekai.com","krxd.net","demdex.net","everesttech.net","agkn.com","rlcdn.com","liveramp.com","pippio.com",
  "adroll.com","perfectaudience.com","rfihub.com","exelator.com","eyeota.net","lotame.com","crwdcntrl.net","w55c.net",
  "amazon-adsystem.com","aaxads.com","adcolony.com","applovin.com","vungle.com","chartboost.com","inmobi.com",
  "mopub.com","smaato.net","startappservice.com","ironsrc.com","supersonicads.com","tapjoy.com","fyber.com","mobfox.com",
  "yahoo-ads.com","ads.yahoo.com","adtechjp.com","advertising.yahoo.com","ads.linkedin.com","ads.twitter.com","ads-twitter.com",
  "analytics.twitter.com","static.ads-twitter.com","ads.pinterest.com","ads.tiktok.com","analytics.tiktok.com","business-api.tiktok.com",
  "adblade.com","adsonar.com","adzerk.net","carbonads.com","buysellads.com","bidr.io","bttrack.com","connexity.net","conversantmedia.com",
  "cpmstar.com","displayvertising.com","emxdgt.com","engagebdr.com","richaudience.com","improvedigital.com","inner-active.mobi",
  "justpremium.com","kargo.com","kixer.com","lkqd.net","loopme.me","mediavine.com","mediamath.com","nativo.com","onetag-sys.com",
  "plista.com","popads.net","popcash.net","propellerads.com","pushwoosh.com","realsrv.com","revcontent.io",
  "servedby-buysellads.com","snigelweb.com","stackadapt.com","steelhousemedia.com","synacor.com","undertone.com","unruly.co",
  "vidazoo.com","viglink.com","exoclick.com","juicyads.com","trafficjunky.net","trafficstars.com","adsterra.com","clickadu.com",
  "hilltopads.net","adcash.com","a-ads.com","coinzilla.com","bitmedia.io","ad-maven.com","admaven.com","monetag.com","richpush.co",
  // analytics / measurement
  "google-analytics.com","googletagmanager.com","googletagservices.com","analytics.google.com","stats.g.doubleclick.net",
  "scorecardresearch.com","quantserve.com","quantcount.com","comscore.com","imrworldwide.com","nielsen.com","chartbeat.com",
  "chartbeat.net","parsely.com","parse.ly","newrelic.com","nr-data.net","segment.io","segment.com","mixpanel.com","amplitude.com",
  "heapanalytics.com","fullstory.com","hotjar.com","hotjar.io","crazyegg.com","mouseflow.com","luckyorange.com","clicktale.net",
  "inspectlet.com","smartlook.com","logrocket.com","sessioncam.com","decibelinsight.com","contentsquare.net","contentsquare.com",
  "tealiumiq.com","tiqcdn.com","ensighten.com","omtrdc.net","2o7.net","adobedtm.com","demdex.com","sc.omtrdc.net",
  "optimizely.com","abtasty.com","vwo.com","visualwebsiteoptimizer.com","kissmetrics.com","kissmetrics.io","woopra.com","statcounter.com",
  "clicky.com","getclicky.com","gosquared.com","piwik.pro","matomo.cloud","hs-analytics.net","hsadspixel.net",
  "hs-banner.com","usemessages.com","bat.bing.com","clarity.ms","c.bing.com","bingads.microsoft.com",
  "connect.facebook.net","pixel.facebook.com","an.facebook.com","analytics.facebook.com",
  "snap.licdn.com","px.ads.linkedin.com","analytics.yahoo.com","udc.yahoo.com","pixel.quantserve.com","sb.scorecardresearch.com",
  "ib.adnxs.com","secure.adnxs.com","pixel.rubiconproject.com","pixel.advertising.com","analytics.snapchat.com",
  "sc-static.net","tr.snapchat.com","ct.pinterest.com","log.pinterest.com","alb.reddit.com","events.reddit.com",
  "pixel-config.reddit.com","trk.pinterest.com","adjust.com","adjust.io",
  "appsflyer.com","kochava.com","singular.net","tenjin.io","mparticle.com",
  
  // fingerprinting / identity
  "fingerprintjs.com","fpjs.io","fpcdn.io","iovation.com","threatmetrix.com","online-metrix.net","bluecava.com",
  "id5-sync.com","liadm.com","tapad.net","adsymptotic.com","permutive.com","permutive.app","ml314.com","bounceexchange.com","bouncex.net",
  "sitescout.com","simpli.fi","semasio.net","sascdn.com","360yield.com","btloader.com",
  // social widgets used for tracking
  "addthis.com","sharethis.com","po.st","shareaholic.com",
  // affiliate / coupon injection
  "awin1.com","zenaps.com","shareasale.com","shareasale-analytics.com","cj.com","emjcd.com","dpbolvw.net","jdoqocy.com","tkqlhce.com",
  "anrdoezrs.net","kqzyfj.com","linksynergy.com","rakutenmarketing.com","impactradius.com","pntra.com","pntrac.com",
  "pntrs.com","avantlink.com","clickbank.net","tradedoubler.com","webgains.com","partnerize.com","prf.hn","skimlinks.com","skimresources.com",
  "go.redirectingat.com","redirectingat.com","fmpub.net","narrativ.com","sovrn.co","dotomi.com","dmtry.com","tynt.com",
  // misc trackers
  "adsco.re","adscore.com","adx.ws","bidtheatre.com","brealtime.com","cxense.com","cdn.cxense.com","dotmetrics.net","evidon.com",
  "gemius.pl","gemius.com","hit.gemius.pl","iperceptions.com","krxd.com","marinsm.com","mookie1.com","nexac.com","oewa.at","pixel.mathtag.com",
  "rubiconproject.net","sitemeter.com","skimlinks.net","statse.webtrendslive.com","webtrends.com","webtrendslive.com",
  "mc.yandex.ru","an.yandex.ru","adfox.yandex.ru","top-fwz1.mail.ru","counter.yadro.ru",
  "cnzz.com","umeng.com","hm.baidu.com","adservice.google.co.uk",
};
static const char* kBannerSelectors =
  "#onetrust-banner-sdk,#onetrust-consent-sdk,#CybotCookiebotDialog,#CybotCookiebotDialogBodyUnderlay,.cc-window,.cc-banner,"
  "#cookie-law-info-bar,#cookie-notice,#cookieconsent,.cookie-banner,.cookie-consent,.cookie-notice,#cookie-banner,#cookie-consent,"
  "#gdpr-cookie-notice,.gdpr-banner,.gdpr-consent,#sp_message_container_,div[id^=\"sp_message_container\"],.qc-cmp2-container,#qc-cmp2-container,"
  "#truste-consent-track,.truste_box_overlay,#usercentrics-root,#didomi-host,.didomi-popup-container,#hs-eu-cookie-confirmation,"
  "#cmpbox,#cmpwrapper,.fc-consent-root,.evidon-banner,#_evidon_banner,#cookiescript_injected,.osano-cm-window,.termsfeed-com---nb";

size_t shieldDomainCount() { return sizeof(kDomains) / sizeof(kDomains[0]); }

static std::string reEsc(const std::string& d) {
  std::string o;
  for (char c : d) { if (c == '.') o += "\\\\"; o += c; }  // JSON text \\. == regex \.
  return o;
}

static void addDomainRule(std::string& out, bool& first, const std::string& dom, bool thirdPartyOnly) {
  if (!first) out += ',';
  first = false;
  out += "{\"trigger\":{\"url-filter\":\"^[a-z]+://([a-z0-9-]+\\\\.)*" + reEsc(dom) + "[:/]\"";
  if (thirdPartyOnly) out += ",\"load-type\":[\"third-party\"]";
  out += "},\"action\":{\"type\":\"block\"}}";
}

std::string shieldRulesJson(const std::vector<std::string>& allowHosts, bool banners, const std::string& userListPath) {
  std::string out = "["; bool first = true;
  std::set<std::string> seen;
  for (const char* d : kDomains) {
    std::string dom = d;
    if (seen.insert(dom).second) addDomainRule(out, first, dom, true);
  }
  // user list: one domain per line, or ABP style ||domain^, or hosts format "0.0.0.0 domain"
  std::string raw;
  if (!userListPath.empty() && readFile(userListPath, raw)) {
    size_t s = 0; int cnt = 0;
    while (s < raw.size() && cnt < 60000) {
      size_t e = raw.find('\n', s); if (e == std::string::npos) e = raw.size();
      std::string l = raw.substr(s, e - s); s = e + 1;
      while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
      if (l.empty() || l[0] == '#' || l[0] == '!' || l[0] == '[') continue;
      if (l.compare(0, 2, "||") == 0) { l = l.substr(2); size_t c = l.find_first_of("^/$"); if (c != std::string::npos) l = l.substr(0, c); }
      else if (l.compare(0, 8, "0.0.0.0 ") == 0) l = l.substr(8);
      else if (l.compare(0, 10, "127.0.0.1 ") == 0) l = l.substr(10);
      size_t sp = l.find_first_of(" \t#"); if (sp != std::string::npos) l = l.substr(0, sp);
      bool ok = !l.empty() && l.find('.') != std::string::npos;
      for (char c : l) if (!(isalnum((unsigned char)c) || c == '.' || c == '-')) ok = false;
      if (ok && seen.insert(l).second) { addDomainRule(out, first, l, false); cnt++; }
    }
  }
  // a few path rules for well-known ad scripts on first-party hosts
  const char* paths[] = {"/adsbygoogle\\\\.js", "/pagead/js/adsbygoogle", "/gpt/pubads_impl", "/gtag/js\\\\?id=", "/fbevents\\\\.js", "/analytics\\\\.js$", "/ga\\\\.js$"};
  for (const char* pth : paths) {
    if (!first) out += ',';
    first = false;
    out += std::string("{\"trigger\":{\"url-filter\":\"") + pth + "\",\"resource-type\":[\"script\"]},\"action\":{\"type\":\"block\"}}";
  }
  if (banners) {
    if (!first) out += ',';
    first = false;
    std::string q; J::esc(q, kBannerSelectors);
    out += "{\"trigger\":{\"url-filter\":\".*\"},\"action\":{\"type\":\"css-display-none\",\"selector\":" + q + "}}";
  }
  // per-site "shield off": must come last so it overrides everything above
  for (auto& h : allowHosts) {
    if (h.empty()) continue;
    if (!first) out += ',';
    first = false;
    out += "{\"trigger\":{\"url-filter\":\".*\",\"if-top-url\":[\"^[a-z]+://([a-z0-9-]+\\\\.)*" + reEsc(h) + "[:/]\"]},\"action\":{\"type\":\"ignore-previous-rules\"}}";
  }
  return out + "]";
}

static bool isTracking(const std::string& k, const std::string& host) {
  static const char* exact[] = {"fbclid","gclid","gclsrc","dclid","msclkid","yclid","twclid","ttclid","li_fat_id","igshid","igsh","mc_eid","mc_cid",
    "_hsenc","_hsmi","hsa_acc","hsa_cam","hsa_grp","hsa_ad","hsa_src","hsa_net","hsa_ver","mkt_tok","oly_enc_id","oly_anon_id","vero_id","vero_conv",
    "s_cid","wickedid","rb_clickid","_openstat","pk_campaign","pk_kwd","pk_source","pk_medium","gbraid","wbraid","fb_action_ids","fb_action_types",
    "fb_source","fb_ref","soc_src","soc_trk","cmpid"};
  for (const char* e : exact) if (k == e) return true;
  if (k.compare(0, 4, "utm_") == 0) return true;
  auto has = [&](const char* h) { return host.find(h) != std::string::npos; };
  // parameters that only track on particular sites (elsewhere they may carry real data)
  if (k == "si") return has("youtu") || has("spotify.com");
  if (k == "trk" || k == "trkInfo") return has("linkedin.com");
  if (k == "spm" || k == "scm") return has("aliexpress");
  if (k == "ref_src" || k == "ref_url") return has("twitter.com") || has("x.com");
  return false;
}

std::string stripTrackingParams(const std::string& url) {
  size_t q = url.find('?'); if (q == std::string::npos) return url;
  size_t h = url.find('#', q);
  std::string base = url.substr(0, q), query = url.substr(q + 1, h == std::string::npos ? std::string::npos : h - q - 1);
  std::string frag = h == std::string::npos ? "" : url.substr(h);
  std::string host = hostOf(url);
  std::string kept; bool changed = false; size_t s = 0;
  while (s <= query.size()) {
    size_t e = query.find('&', s); if (e == std::string::npos) e = query.size();
    std::string part = query.substr(s, e - s); s = e + 1;
    if (!part.empty()) {
      if (isTracking(part.substr(0, part.find('=')), host)) changed = true;
      else { if (!kept.empty()) kept += '&'; kept += part; }
    }
    if (e >= query.size()) break;
  }
  if (!changed) return url;
  return base + (kept.empty() ? "" : "?" + kept) + frag;
}

}  // namespace W
