import QtQuick
import QtQuick.Shapes
import "icons.js" as Icons

// Right-hand preview card for dedicated file and clipboard search.
// Metadata appears immediately; image/text content arrives later without
// showing the previous selection's content. No spinner or layout shift.
Item {
    id: paneRoot
    anchors.fill: parent
    objectName: "previewPane"
    Accessible.name: paneRoot.context === "clipboard" ? "Clipboard preview" : "File preview"
    Accessible.description: paneRoot.title.length > 0
                          ? paneRoot.title + " preview"
                          : (paneRoot.context === "clipboard"
                             ? "No selected clipboard entry"
                             : "No selected file")

    readonly property var preview: backend.preview || ({})
    readonly property string kind: String(preview.kind || "none")
    readonly property string context: String(preview.context || "file")
    readonly property bool imageReady: preview.imageReady === true
    readonly property bool textReady: preview.textReady === true
    readonly property string imageUrl: String(preview.imageUrl || "")
    readonly property string textContent: String(preview.text || "")
    readonly property bool textTruncated: preview.textTruncated === true
    readonly property string message: String(preview.message || "")
    readonly property string title: String(preview.name || "")
    readonly property string typeLabel: String(preview.typeLabel || "")
    readonly property string sizeLabel: String(preview.sizeLabel || "")
    readonly property string dimensionsLabel: String(preview.dimensionsLabel || "")
    readonly property string modifiedLabel: String(preview.modifiedLabel || "")
    readonly property string displayPath: String(preview.displayPath || "")

    readonly property bool showImage: kind === "image" && imageReady && imageUrl.length > 0
    readonly property bool showText: kind === "text" && textReady && textContent.length > 0
    readonly property bool showPlaceholder: !showImage && !showText
    readonly property string placeholderIcon: {
        if (kind === "folder")
            return "folder"
        if (kind === "unavailable")
            return "warning"
        if (kind === "none")
            return context === "clipboard" ? "clipboard" : "search"
        if (context === "clipboard")
            return (kind === "image" || typeLabel === "Clipboard image") ? "image" : "clipboard"
        return "file"
    }
    readonly property string placeholderMessage: {
        if (kind === "none") {
            if (message.length > 0)
                return message
            return context === "clipboard"
                ? "Select a clipboard entry to preview"
                : "Select a file to preview"
        }
        if (kind === "unavailable") {
            if (message.length > 0)
                return message
            return context === "clipboard" ? "Clipboard item is unavailable" : "File is unavailable"
        }
        if (kind === "unsupported")
            return message.length > 0 ? message : "Preview not available for this file type"
        if (kind === "text" && textReady && textContent.length === 0) {
            if (message.length > 0)
                return message
            return context === "clipboard" ? "Empty text" : "Empty file"
        }
        if (kind === "folder")
            return ""
        return ""
    }
    readonly property string detailLine: {
        const parts = []
        if (typeLabel.length > 0)
            parts.push(typeLabel)
        if (dimensionsLabel.length > 0)
            parts.push(dimensionsLabel)
        if (sizeLabel.length > 0)
            parts.push(sizeLabel)
        if (kind === "text" && textTruncated)
            parts.push("excerpt")
        return parts.join(" \u00B7 ")
    }

    component IconView: Item {
        id: iconRoot
        property string name: "file"
        property color color: theme.tinyTextSecondary
        property real size: 18
        property real strokeWidth: 1.7

        implicitWidth: size
        implicitHeight: size

        Shape {
            width: 24
            height: 24
            transform: Scale {
                origin.x: 0
                origin.y: 0
                xScale: iconRoot.size / 24
                yScale: iconRoot.size / 24
            }

            ShapePath {
                fillColor: Icons.isFilled(iconRoot.name) ? iconRoot.color : "transparent"
                strokeColor: Icons.isFilled(iconRoot.name) ? "transparent" : iconRoot.color
                strokeWidth: iconRoot.strokeWidth * 24 / Math.max(1, iconRoot.size)
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: Icons.pathFor(iconRoot.name) }
            }
        }
    }

    // Faint vertical rule separating results from the preview column.
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: 12
        anchors.bottomMargin: 12
        width: 1
        color: theme.tinySeparator
    }

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.topMargin: 8
        anchors.bottomMargin: 8
        radius: 12
        color: theme.tinyCardFill
        border.color: theme.tinyCardStroke
        border.width: 1
        clip: true

        Item {
            id: metadata
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.topMargin: 14
            height: 94

            Text {
                id: titleText
                objectName: "previewTitle"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 38
                text: paneRoot.title
                textFormat: Text.PlainText
                color: theme.tinyTextPrimary
                font.family: theme.uiFontFamily
                font.pixelSize: 14
                font.weight: Font.DemiBold
                wrapMode: Text.WrapAnywhere
                maximumLineCount: 2
                elide: Text.ElideRight
                verticalAlignment: Text.AlignTop
            }

            Text {
                id: detailText
                objectName: "previewDetail"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: titleText.bottom
                anchors.topMargin: 3
                height: 16
                text: paneRoot.detailLine
                textFormat: Text.PlainText
                color: theme.tinyTextSecondary
                font.family: theme.uiFontFamily
                font.pixelSize: 12
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
            }

            Text {
                id: modifiedText
                objectName: "previewModified"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: detailText.bottom
                height: 15
                visible: text.length > 0
                text: paneRoot.modifiedLabel.length > 0
                      ? "Modified " + paneRoot.modifiedLabel
                      : ""
                textFormat: Text.PlainText
                color: theme.tinyTextTertiary
                font.family: theme.uiFontFamily
                font.pixelSize: 11
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
            }

            Text {
                id: pathText
                objectName: "previewPath"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: modifiedText.bottom
                anchors.topMargin: paneRoot.modifiedLabel.length > 0 ? 1 : 0
                height: 15
                text: paneRoot.displayPath
                textFormat: Text.PlainText
                color: theme.tinyTextTertiary
                font.family: theme.monoFontFamily
                font.pixelSize: 11
                elide: Text.ElideMiddle
                verticalAlignment: Text.AlignVCenter
            }
        }

        Item {
            id: contentArea
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: metadata.bottom
            anchors.topMargin: 10
            anchors.bottom: parent.bottom
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.bottomMargin: 14
            clip: true

            Image {
                id: previewImage
                objectName: "previewImage"
                anchors.fill: parent
                visible: paneRoot.showImage && status === Image.Ready
                source: paneRoot.showImage ? paneRoot.imageUrl : ""
                sourceSize: Qt.size(384, 384)
                fillMode: Image.PreserveAspectFit
                horizontalAlignment: Image.AlignHCenter
                verticalAlignment: Image.AlignVCenter
                asynchronous: false
                cache: false
                smooth: true
                mipmap: false
            }

            Text {
                id: previewText
                objectName: "previewText"
                anchors.fill: parent
                visible: paneRoot.showText
                text: paneRoot.textContent
                textFormat: Text.PlainText
                wrapMode: Text.NoWrap
                elide: Text.ElideNone
                clip: true
                color: theme.tinyTextPrimary
                font.family: theme.monoFontFamily
                font.pixelSize: 11
                lineHeight: 15
                lineHeightMode: Text.FixedHeight
                verticalAlignment: Text.AlignTop
                horizontalAlignment: Text.AlignLeft
                opacity: 0.92
            }

            Column {
                id: placeholder
                objectName: "previewPlaceholder"
                visible: paneRoot.showPlaceholder
                anchors.centerIn: parent
                width: Math.min(parent.width, 240)
                spacing: 12

                Item {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 88
                    height: 88

                    Rectangle {
                        anchors.fill: parent
                        radius: 22
                        color: theme.tinyControlSurface
                        border.width: 1
                        border.color: theme.tinyCardStroke
                    }

                    IconView {
                        anchors.centerIn: parent
                        name: paneRoot.placeholderIcon
                        color: theme.tinyTextSecondary
                        size: 38
                        strokeWidth: 1.6
                    }
                }

                Text {
                    objectName: "previewMessage"
                    visible: text.length > 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: paneRoot.placeholderMessage
                    textFormat: Text.PlainText
                    color: theme.tinyTextSecondary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    elide: Text.ElideRight
                }
            }
        }
    }
}
