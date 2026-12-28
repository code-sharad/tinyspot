import QtQuick
import "icons.js" as Icons

// Shared monochrome stroke/icon renderer for every TinySpot surface.
// The C++ image provider rasterizes the 24x24 path with QPainter
// antialiasing at the exact device pixel size, so icons stay crisp on the
// default software backend and at fractional display scales.
Item {
    id: iconRoot

    property string name: "gear"
    property color color: theme.tinyTextSecondary
    property real size: 18
    property real strokeWidth: 1.8

    implicitWidth: size
    implicitHeight: size

    Image {
        anchors.fill: parent
        source: Icons.iconSource(iconRoot.name, iconRoot.color,
                                 iconRoot.size, iconRoot.strokeWidth)
        sourceSize: Qt.size(iconRoot.size, iconRoot.size)
        fillMode: Image.PreserveAspectFit
        smooth: true
        cache: true
    }
}
