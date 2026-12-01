import QtQuick
import QtQuick.Window
import "WisdomUI"

Window {
  id: win; width: 1100; height: 700; visible: true; title: "Wisdom (Qt Quick prototype)"
  property int space: 0
  property int cur: 3
  property var spaces: [{n: "Home", c: "#4f7cff"}, {n: "Work", c: "#3fb950"}, {n: "Fun", c: "#e5534b"}]
  property bool tintOn: Core.setting("tintChrome")
  color: tintOn ? Theme.tint(spaces[space].c) : (Theme.dark ? "#1c1c1f" : "#f2f2f4")
  Behavior on color { ColorAnimation { duration: 260; easing.type: Easing.OutQuad } }

  ListModel { id: tabs
    ListElement { t: "Github"; pin: true } ListElement { t: "Are.na"; pin: true } ListElement { t: "Typewolf"; pin: true }
    ListElement { t: "Fonts In Use"; pin: false } ListElement { t: "Typography - Wikipedia"; pin: false }
    ListElement { t: "Bauhaus - Wikipedia"; pin: false } ListElement { t: "Dieter Rams"; pin: false } }

  Item { id: side; width: 220; height: parent.height
    function rowY(i) { var n = 0; for (var k = 0; k < i; k++) if (!tabs.get(k).pin) n++; return 110 + n * (Theme.rowH + 2) }
    WPill { x: 8; width: side.width - 16; targetY: side.rowY(win.cur) }
    Text { x: 16; y: 18; text: "+  New Tab"; font.pixelSize: 12; font.weight: Font.Medium; color: Theme.ink; opacity: .45 }
    Row { x: 8; y: 52; spacing: 6
      Repeater { model: 3
        Item { width: (side.width - 28) / 3; height: Theme.pinH
          scale: pm.pressed ? Motion.giveScale : 1; Behavior on scale { NumberAnimation { duration: 120 } }
          Rectangle { anchors.fill: parent; radius: 12; color: Theme.wash; opacity: pm.containsMouse ? .10 : .05; Behavior on opacity { NumberAnimation { duration: Motion.fade } } }
          Rectangle { width: 18; height: 18; radius: 4; color: Theme.wash; opacity: .25; anchors.centerIn: parent }
          MouseArea { id: pm; anchors.fill: parent; hoverEnabled: true } } } }
    Repeater { model: tabs
      delegate: WRow { visible: !pin; x: 8; width: side.width - 16; y: dh.active ? startY + dh.translation.y : side.rowY(index);
        property real startY: 0; z: dh.active ? 10 : 0; scale: dh.active ? 1.03 : 1
        DragHandler { id: dh; yAxis.enabled: true; xAxis.enabled: false; target: null; cursorShape: Qt.ArrowCursor
          onActiveChanged: if (active) startY = side.rowY(index)
          onTranslationChanged: if (active) {
            var t = Math.round((startY + translation.y - 110) / (Theme.rowH + 2)) + 3
            t = Math.max(3, Math.min(tabs.count - 1, t))
            if (t !== index) { var wasCur = (win.cur === index); tabs.move(index, t, 1); if (wasCur) win.cur = t; else if (win.cur > index && win.cur <= t) win.cur--; else if (win.cur < index && win.cur >= t) win.cur++ } } }
        text: t; selected: index === win.cur; closable: true
        Behavior on y { enabled: !dh.active; SpringAnimation { spring: 5; damping: .45; epsilon: .25 } }
        onClicked: win.cur = index
        onClosed: closeAnim.start()
        SequentialAnimation { id: closeAnim
          ParallelAnimation { NumberAnimation { target: wr; property: "opacity"; to: 0; duration: 130 } NumberAnimation { target: wr; property: "scale"; to: 0.9; duration: 130 } }
          ScriptAction { script: { if (win.cur >= index && win.cur > 0) win.cur--; tabs.remove(index) } } }
        id: wr } }
    WheelHandler { property real acc: 0; property bool rest: true; acceptedDevices: PointerDevice.TouchPad | PointerDevice.Mouse
      onWheel: (e) => { if (!rest) return; acc += e.angleDelta.x; if (Math.abs(acc) > 70) { win.space = (win.space + (acc < 0 ? 1 : 2)) % 3; acc = 0; rest = false; restT.restart() } }
      property Timer restT: Timer { interval: 450; onTriggered: { parent.rest = true } } }
    Row { anchors.horizontalCenter: parent.horizontalCenter; y: parent.height - 34; spacing: 2
      Repeater { model: win.spaces
        Item { width: 30; height: 26
          Rectangle { anchors.fill: parent; radius: 9; color: Theme.wash; opacity: index === win.space ? .10 : (sm.containsMouse ? .06 : 0); Behavior on opacity { NumberAnimation { duration: Motion.fade } } }
          Text { anchors.centerIn: parent; text: modelData.n[0]; font.pixelSize: 12; font.weight: Font.Bold; color: index === win.space ? modelData.c : Theme.ink; opacity: index === win.space ? 1 : .55 }
          MouseArea { id: sm; anchors.fill: parent; hoverEnabled: true; onClicked: win.space = index } } } }
  }

  Rectangle { x: 220; y: 52; width: parent.width - 228; height: parent.height - 60; radius: Theme.cardRadius; color: Theme.ground
    Text { anchors.centerIn: parent; text: "page content goes here"; color: "#999"; font.pixelSize: 16 } }

  MouseArea { anchors.fill: parent; z: 50; enabled: menu.open || dl.open; onClicked: { menu.open = false; dl.open = false } }
  Row { id: bar; x: 232; y: 14; spacing: 4
    WIconButton { glyph: "‹"; enabledBtn: page.canGoBack; onClicked: page.goBack() } WIconButton { glyph: "›"; enabledBtn: page.canGoForward; onClicked: page.goForward() } WIconButton { glyph: "⟳"; onClicked: page.reload() } }
  PageContract { id: page; canGoBack: true; url: "https://en.wikipedia.org/wiki/Bauhaus" }
  WAddressBar { id: addr; x: 330; y: 14; width: win.width - 330 - 124; url: page.url
    onSubmitted: (t) => { var u = Core.resolve(t); if (!u) shake(); else { page.load(Core.clean(u)); Core.visit(u, u) } } }
  WIconButton { x: win.width - 44; y: 14; glyph: "≡"; onClicked: menu.open = !menu.open }
  property int bmTick: 0
  Connections { target: Core; function onBookmarksChanged() { win.bmTick++ } }
  WIconButton { x: win.width - 112; y: 14; glyph: (win.bmTick, Core.isBookmarked(page.url)) ? "★" : "☆"; onClicked: Core.toggleBookmark(page.url, page.title || page.url) }
  WIconButton { x: win.width - 78; y: 14; glyph: "⤓"; onClicked: dl.open = !dl.open }
  WDownloads { id: dl; z: 60; x: win.width - 300; y: 46; items: [{name: "bauhaus-poster.pdf", progress: 0.62}, {name: "inter-font.zip", progress: 1}] }
  WSheet { id: sheet; onChanged: (k, v) => { Core.setSetting(k, v); if (k === "tintChrome") win.tintOn = v }
    rows: [["shield","Block trackers and ads","Built-in list of " + Core.shieldDomains() + " domains"],["stripTrackers","Strip tracking links","Removes utm_ and click ids from URLs"],["gpc","Send Global Privacy Control","Tells sites not to sell your data"],["fpProtect","Fingerprint protection","Adds noise to canvas and timers"],["httpsFirst","HTTPS first","Upgrades links to secure connections"],["tintChrome","Tint window with space colour","Pastel colour from the active space"]].map(r => ({key: r[0], label: r[1], hint: r[2], on: Core.setting(r[0])})) }
  Shortcut { sequence: "Ctrl+,"; onActivated: sheet.open = true }
  WLauncher { id: launcher; onQueryChanged: (t) => results = t ? Core.suggest(t, 6) : []
    onChosen: (t) => { var u = Core.resolve(t); if (u) { page.load(Core.clean(u)); Core.visit(u, u) } } }
  Shortcut { sequence: "Ctrl+L"; onActivated: addr.focusAll() }
  Shortcut { sequence: "Ctrl+K"; onActivated: launcher.open = true }
  Shortcut { sequence: "Ctrl+D"; onActivated: Theme.dark = !Theme.dark }
  WMenu { id: menu; z: 60; x: win.width - 250; y: 46
    items: [["New Tab","Ctrl+T"],["New Private Tab","Ctrl+Shift+N"],["Find on Page","Ctrl+F"],["Reader Mode","Ctrl+R"],["Downloads","Ctrl+J"],["Settings","Ctrl+,"]] }
}
