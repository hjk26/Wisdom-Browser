import QtQuick
Item { id: s; property bool on: false; signal toggled(bool v); width: 34; height: 20
  Rectangle { anchors.fill: parent; radius: 10; color: s.on ? "#34c759" : (Theme.dark ? "#555" : "#d4d4d8"); Behavior on color { ColorAnimation { duration: 140 } } }
  Rectangle { y: 2; width: 16; height: 16; radius: 8; color: "white"; x: s.on ? 16 : 2
    Behavior on x { SpringAnimation { spring: 10; damping: 0.7; epsilon: 0.1 } } scale: m.pressed ? 1.15 : 1; Behavior on scale { NumberAnimation { duration: 100 } } }
  MouseArea { id: m; anchors.fill: parent; onClicked: { s.on = !s.on; s.toggled(s.on) } } }
