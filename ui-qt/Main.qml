import QtQuick
import QtQuick.Window
import "WisdomUI"

Window {
  id: win; width: 1100; height: 700; visible: true; title: "Wisdom (Qt Quick prototype)"
  property int space: 0
  property int cur: 3
  property var spaces: [{n: "Home", c: "#4f7cff"}, {n: "Work", c: "#3fb950"}, {n: "Fun", c: "#e5534b"}]
  color: Theme.tint(spaces[space].c)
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
          Rectangle { anchors.fill: parent; radius: 12; color: "black"; opacity: pm.containsMouse ? .10 : .05; Behavior on opacity { NumberAnimation { duration: Motion.fade } } }
          Rectangle { width: 18; height: 18; radius: 4; color: "black"; opacity: .25; anchors.centerIn: parent }
          MouseArea { id: pm; anchors.fill: parent; hoverEnabled: true } } } }
    Repeater { model: tabs
      delegate: WRow { visible: !pin; x: 8; width: side.width - 16; y: side.rowY(index); text: t; selected: index === win.cur; closable: true
        Behavior on y { SpringAnimation { spring: 5; damping: .45; epsilon: .25 } }
        onClicked: win.cur = index } }
    Row { anchors.horizontalCenter: parent.horizontalCenter; y: parent.height - 34; spacing: 2
      Repeater { model: win.spaces
        Item { width: 30; height: 26
          Rectangle { anchors.fill: parent; radius: 9; color: "black"; opacity: index === win.space ? .10 : (sm.containsMouse ? .06 : 0); Behavior on opacity { NumberAnimation { duration: Motion.fade } } }
          Text { anchors.centerIn: parent; text: modelData.n[0]; font.pixelSize: 12; font.weight: Font.Bold; color: index === win.space ? modelData.c : Theme.ink; opacity: index === win.space ? 1 : .55 }
          MouseArea { id: sm; anchors.fill: parent; hoverEnabled: true; onClicked: win.space = index } } } }
  }

  Rectangle { x: 220; y: 8; width: parent.width - 228; height: parent.height - 16; radius: Theme.cardRadius; color: Theme.ground
    Text { anchors.centerIn: parent; text: "page content goes here"; color: "#999"; font.pixelSize: 16 } }

  Rectangle { x: win.width - 44; y: 10; width: 30; height: 28; radius: Theme.radius; color: "black"; opacity: mbm.containsMouse ? .10 : .05
    Text { anchors.centerIn: parent; text: "≡"; font.pixelSize: 16 }
    MouseArea { id: mbm; anchors.fill: parent; hoverEnabled: true; onClicked: menu.open = !menu.open } }
  WMenu { id: menu; x: win.width - 250; y: 46
    items: [["New Tab","Ctrl+T"],["New Private Tab","Ctrl+Shift+N"],["Find on Page","Ctrl+F"],["Reader Mode","Ctrl+R"],["Downloads","Ctrl+J"],["Settings","Ctrl+,"]] }
}
