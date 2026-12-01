import QtQuick
// Popover menu: springs in from its corner, one highlight that slides between items.
Item {
  id: menu
  property bool open: false
  property var items: []            // [[label, shortcut], ...]
  signal triggered(int index)
  property int hov: -1
  width: 236; height: col.height + 16
  visible: opacity > 0.01; opacity: open ? 1 : 0; scale: open ? 1 : 0.96; transformOrigin: Item.TopRight
  Behavior on opacity { NumberAnimation { duration: Motion.fade } }
  Behavior on scale { SpringAnimation { spring: Motion.peek.spring; damping: 0.55; epsilon: 0.001 } }
  Rectangle { anchors.fill: parent; anchors.topMargin: 6; radius: Theme.launcherRadius + 1; color: Theme.wash; opacity: .12 }
  Rectangle { anchors.fill: parent; radius: Theme.launcherRadius; color: Theme.dark ? "#26262a" : "#fbfbfd"; border.color: "#14000000" }
  Rectangle { x: 8; width: parent.width - 16; height: Theme.rowH; radius: 8; color: Theme.wash; opacity: .07; visible: menu.hov >= 0
    y: 8 + Math.max(0, menu.hov) * Theme.rowH; Behavior on y { SpringAnimation { spring: 9; damping: .6; epsilon: .25 } } }
  Column { id: col; x: 8; y: 8; width: parent.width - 16
    Repeater { model: menu.items
      Item { width: parent.width; height: Theme.rowH
        Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: modelData[0]; font.pixelSize: 13; font.family: Theme.family; color: Theme.ink }
        Text { anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter; text: modelData[1]; font.pixelSize: 11; color: Theme.ink; opacity: .4 }
        MouseArea { anchors.fill: parent; hoverEnabled: true; onEntered: menu.hov = index; onExited: if (menu.hov === index) menu.hov = -1
          onClicked: { menu.open = false; menu.triggered(index) } } } } }
}
