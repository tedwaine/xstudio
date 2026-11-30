// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Layouts

import xStudio 1.0
import xstudio.qml.helpers 1.0
import xstudio.qml.models 1.0
import xstudio.qml.bookmarks 1.0

Rectangle{ id: sec1
    color: "transparent"

    property bool isHovered: thumbMArea.containsMouse ||
        noteTypeCombo.hovered || noteTypeCombo.popupOptions.opened

    property var metadataChanged: metadataChangedRole
    property var decoratorModel: []
    property alias bookmark_categories: __bookmark_categories.value
    property var bookmark_options: []

    onMetadataChangedChanged: updateDecorations()

    onBookmark_categoriesChanged: {
        let new_options = []
        for (var i = 0; i < bookmark_categories.length; i++) {
            new_options.push("" + bookmark_categories[i].text)
        }
        bookmark_options = new_options
    }

    function updateDecorations() {
        let meta = bookmarksModelNew.getJSON(bookmarkFilterModel.mapToSource(bookmarkFilterModel.index(index,0)), "/ui/decorators")
        if(meta != undefined) {
            let tmp = []
            for (const [key, value] of Object.entries(meta)) {
              tmp.push([key, value])
            }
            decoratorModel = tmp
        }
    }

    Item {
        anchors.fill: parent

        XsImagePainter { id: thumb
            image: thumbnailRole
            width: parent.width
            height: width / (16/9)

            MouseArea { id: thumbMArea
                anchors.fill: parent
                propagateComposedEvents: true
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: jumpToNote(ownerRole, startFrameRole, frameFromTimecodeRole)
            }

            Row {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.topMargin: 6
                anchors.leftMargin: 6
                spacing: 4

                Repeater {
                    model: decoratorModel

                    XsPrimaryButton {
                        imgSrc: modelData[1].icon || modelData[1]
                        height: 20
                        width: 20
                        background: Item{}
                        imgOverlayColor: XsStyleSheet.hintColor
                        toolTip: modelData[1].tooltip || ""

                        // layer.enabled: true
                        // layer.effect: DropShadow{
                        //     verticalOffset: 1
                        //     horizontalOffset: 1
                        //     color: "#010101"
                        //     radius: 1
                        //     samples: 3
                        //     spread: 0.5
                        // }
                    }
                }
            }
        }

        Rectangle{visible: isActive; anchors.fill: parent; color: "transparent"; border.width: borderWidth*2; border.color: highlightColor }

        XsText{
            visible: sec1.isHovered
            text: "Go To Frame"//: "+startFrameRole
            anchors.centerIn: thumb
            style: Text.Outline
            font.pixelSize: XsStyleSheet.fontSize + 4
            color: highlightColor
        }

        XsPreference {
            id: __bookmark_categories
            path: "/core/bookmark/category"
        }

        Rectangle {
            width: parent.width
            height: 24
            anchors.bottom: parent.bottom
            color: panelColor
            z: -1

            XsComboBox {
                id: noteTypeCombo
                model: sec1.bookmark_options
                anchors.fill: parent
                displayText: categoryRole
                onDisplayTextChanged: console.log("Display text changed: ", displayText)
                textColorNormal: popupOptions.opened? XsStyleSheet.primaryTextColor : categoryRole=="-"? "grey" : XsStyleSheet.primaryTextColor

                onActivated: (index) => {

                    let col = bookmark_categories[index].colour ? bookmark_categories[index].colour : ""
                    let cat = bookmark_categories[index].text
                    console.log("Activated index: ", index, "Category: ", cat, "Colour: ", col)
                    categoryRole = cat
                    colourRole = col
                    last_note_category = cat
                    last_note_colour = col
                }

                Rectangle {
                    anchors.fill: parent
                    color: colourRole != undefined ? colourRole : transparent
                    opacity: 0.3
                }
            }
        }

    }


}