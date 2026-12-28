import QtQuick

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
    readonly property string metaLabel: String(preview.metaLabel || "")
    readonly property string dimensionsLabel: String(preview.dimensionsLabel || "")
    readonly property string modifiedLabel: String(preview.modifiedLabel || "")
    readonly property string displayPath: String(preview.displayPath || "")

    readonly property bool hasImageKind: kind === "image" || kind === "pdf" || kind === "video"
    readonly property bool showImage: hasImageKind && imageReady && imageUrl.length > 0
    readonly property bool showText: kind === "text" && textReady && textContent.length > 0
    readonly property bool showPlaceholder: !showImage && !showText
    readonly property string placeholderIcon: {
        if (kind === "folder")
            return "folder"
        if (kind === "video")
            return "play"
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
        if (hasImageKind && !imageReady && message.length > 0)
            return message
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
        if (metaLabel.length > 0)
            parts.push(metaLabel)
        if (dimensionsLabel.length > 0)
            parts.push(dimensionsLabel)
        if (sizeLabel.length > 0)
            parts.push(sizeLabel)
        if (kind === "text" && textTruncated)
            parts.push("excerpt")
        return parts.join(" \u00B7 ")
    }

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.topMargin: 8
        anchors.bottomMargin: 8
        radius: 12
        color: theme.uiCardFill
        border.color: theme.uiCardStroke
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
                color: theme.uiTextPrimary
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
                color: theme.uiTextSecondary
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
                color: theme.uiTextTertiary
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
                color: theme.uiTextTertiary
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
                color: theme.uiTextPrimary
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

                IconTile {
                    anchors.horizontalCenter: parent.horizontalCenter
                    diameter: 88
                    cornerRatio: 0.25
                    iconRatio: 38 / 88
                    strokeWidth: 1.6
                    iconName: paneRoot.placeholderIcon
                    iconColor: theme.uiTextSecondary
                    tintTop: theme.uiControlSurface
                    tintBottom: theme.uiControlSurface
                    borderColor: theme.uiCardStroke
                    borderWidth: 1
                }

                Text {
                    objectName: "previewMessage"
                    visible: text.length > 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: paneRoot.placeholderMessage
                    textFormat: Text.PlainText
                    color: theme.uiTextSecondary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    elide: Text.ElideRight
                }
            }
        }
    }
}
