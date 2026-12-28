import QtQuick
import "icons.js" as Icons

// Rounded gradient icon tile (result rows, settings navigation, preview
// placeholders). The complete tile, border and inner glyph are rasterized by
// IconImageProvider with QPainter antialiasing, avoiding the software scene
// graph's aliased rounded-gradient corners and borders.
Item {
    id: tile

    property string glyph: ""
    property string iconName: ""
    property color tintTop: "#a9a9af"
    property color tintBottom: "#77777d"
    property int diameter: 26
    property real cornerRatio: 0.26
    property color borderColor: Qt.rgba(1, 1, 1, 0.20)
    property real borderWidth: 1
    property real iconRatio: 0.60
    property color iconColor: "#ffffff"
    property real strokeWidth: 2.0

    implicitWidth: diameter
    implicitHeight: diameter

    Image {
        anchors.fill: parent
        source: Icons.tileSource(tile.iconName, tile.tintTop, tile.tintBottom,
                                 tile.diameter, tile.cornerRatio, tile.borderColor,
                                 tile.borderWidth, tile.iconRatio, tile.iconColor,
                                 tile.strokeWidth)
        sourceSize: Qt.size(tile.diameter, tile.diameter)
        fillMode: Image.PreserveAspectFit
        smooth: true
        cache: true
    }

    Text {
        anchors.centerIn: parent
        visible: tile.iconName.length === 0
        text: tile.glyph
        textFormat: Text.PlainText
        color: tile.iconColor
        font.family: theme.monoFontFamily
        font.pixelSize: Math.round(tile.diameter * 0.58)
        font.weight: Font.DemiBold
    }
}
