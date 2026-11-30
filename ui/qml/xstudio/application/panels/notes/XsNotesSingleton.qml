// SPDX-License-Identifier: Apache-2.0

import QtQuick
import xstudio.qml.viewport 1.0

import xStudio 1.0

Item {

    XsPreference {
        id: __note_category
        path: "/core/bookmark/note_category"
    }
    property alias last_note_category: __note_category.value

    XsPreference {
        id: __note_colour
        path: "/core/bookmark/note_colour"
    }
    property alias last_note_colour: __note_colour.value

    XsHotkey {
        sequence: ";"
        name: "Create new note"
        description: "Creates a new empty note on the current frame, but only if one doesn't already exist."
        context: "any"
        onActivated: {

            var nm = currentOnScreenMediaData.values.mediaDisplayInfoRole[3]
            sessionFunctions.bookmarkOnScreenMedia(last_note_category, last_note_colour, nm)

        }
    }
}