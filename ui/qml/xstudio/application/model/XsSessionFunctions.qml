import QtQuick
import QuickFuture 1.0
import QuickPromise 1.0

import xstudio.qml.helpers 1.0
import xstudio.qml.models 1.0
import xstudio.qml.clipboard 1.0
import xStudio 1.0

Item {


    /**************************************************************

    COMMON FUNCTIONS

    ****************************************************************/

    function loadMedia(media_urls) {

        let py_args = {'media_urls': []}
        media_urls.forEach(function(item) {
            py_args['media_urls'].push(String(item))
        })
        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "load_media", py_args)
        ).then(function(result) {
        },
        function(__rr) {
            console.log("ERROR", __rr)
        })

    }

    function createPlaylist(name, select=true) {

        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "create_playlist", {'name': name, 'select': select})
        ).then(function(result) {
        },
        function(__rr) {
            console.log("ERROR", __rr)
        })
    }

    function handleDragDrop(action, drop_data, target_session_object) {

        console.log("handleDragDrop", action, JSON.stringify(drop_data), target_session_object)
        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "handle_drag_drop", {'action': action, 'drop_data': drop_data, 'target_session_object': target_session_object})
        ).then(function(result) {
        },
        function(__rr) {
            dialogHelpers.errorDialogFunc(
                "Handle Drag Drop Error",
                "An error occurred while handling the drag and drop operation: " + __rr
            )
        })

    }

    function reorderMediaList(container_uuid, before_uuid, to_move_uuids) {

        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "reorder_media_in_current_container", {'before_uuid': before_uuid, 'media_to_move_uuids': to_move_uuids})
        ).then(function(result) {
        },
        function(__rr) {
            dialogHelpers.errorDialogFunc(
                "Reorder Media List Error",
                "An error occurred while reordering the media list: " + __rr
            )
        })

    }

    function rescanMedia(media_uuids) {

        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "rescan_media", {'media_uuids': media_uuids})
        ).then(function(result) {
        },
        function(__rr) {
            dialogHelpers.errorDialogFunc(
                "Rescan Media Error",
                "An error occurred while rescanning media: " + __rr
            )
        })

    }

    function invalidateCache(media_uuids) {

        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "invalidate_cache", {'media_uuids': media_uuids})
        ).then(function(result) {
        },
        function(__rr) {
            dialogHelpers.errorDialogFunc(
                "Invalidate Cache Error",
                "An error occurred while invalidating the cache: " + __rr
            )
        })

    }

    function decomposeMedia(container_uuid, media_uuids) {

        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "decompose_media", {'container_uuid': container_uuid, 'media_uuids': media_uuids})
        ).then(function(result) {
        },
        function(__rr) {
            dialogHelpers.errorDialogFunc(
                "Decompose Media Error",
                "An error occurred while decomposing media: " + __rr
            )
        })

    }

    function sortMediaByDisplayInfoColumn(sort_column_idx, ascending) {

        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "sort_media_by_display_info_column", {'sort_column_idx': sort_column_idx, 'ascending': ascending})
        ).then(function(result) {
        },
        function(__rr) {
            dialogHelpers.errorDialogFunc(
                "Sort Media Error",
                "An error occurred while sorting media: " + __rr
            )
        })

    }

    function getTimelineExportTypes() {
        return helpers.pythonCallback("UtilityPythonPlugin", "get_timeline_export_types", {})
    }

    XsPreference {
        id: sessionRate
        path: "/core/session/media_rate"
    }

    Clipboard {
      id: clipboard
    }


    function yyyymmdd(separator="", date=new Date()) {
        return String(date.getFullYear()) + separator + String(date.getMonth()+1).padStart(2, '0') + separator + String(date.getUTCDate()).padStart(2, '0')
    }

    function addDatedDivider() {
        theSessionData.createDivider(yyyymmdd("-"))
    }

    function addPlaylist(new_name, button) {
        if (button == "Add") {
            sessionFunctions.createPlaylist(new_name)
        }
    }

    function addPlaylistChild(name, type) {
        let targetUuid = playlistsSelectionModel.currentIndex.valid ? playlistsModelData.getRoleData(playlistsSelectionModel.currentIndex, "uuidRole") : null
        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "add_playlist_child", {'target_uuid': targetUuid, 'container_type': type, 'name': name})
            ).then(function(result) {
        },
        function(__rr) {
            dialogHelpers.errorDialogFunc(
                "Add Playlist Child ...",
                "An error occurred while adding a playlist child: " + __rr
                )
        })
    }

    function addSubset(new_name, button) {
        if (button == "Add") {
            addPlaylistChild(new_name, "Subset")
        }
    }

    function addContactSheet(new_name, button) {
        if (button == "Add") {
            addPlaylistChild(new_name, "ContactSheet")
        }
    }

    function addTimeline(new_name, fps, button) {
        if (button == "Add") {
            addPlaylistChild(new_name, "Timeline")
        }
    }

    function addDivider(new_name, button) {
        if (button == "Add") {
            addPlaylistChild(new_name, "ContainerDivider")
        }
    }

    function renamePlaylist() {

        // FIXME
        if(playlistsSelectionModel.selectedIndexes.length != 1) {
            dialogHelpers.errorDialogFunc(
                "Rename Playlist ...",
                "Please select a single item to rename."
                )
        } else {
            let index = playlistsSelectionModel.selectedIndexes[0]
            let name = playlistsModelData.getRoleData(index, "nameRole")
            let type = playlistsModelData.getRoleData(index, "typeRole")
            dialogHelpers.textInputDialog(
                function(new_name, button) {
			        if (button == "Cancel") return
			        playlistsModelData.setRoleData(index, new_name, "nameRole")
				},
                "Rename " + type,
                "Enter a new name for the " + type,
                name,
                ["Cancel", "Rename " + type])
        }
    }

    function removeUnusedMedia() {
        // FIXME
        for (var idx = 0; idx < playlistsSelectionModel.selectedIndexes.length; ++idx) {
            if (playlistsModelData.getRoleData(playlistsSelectionModel.selectedIndexes[idx], "typeRole") == "Playlist") {
                playlistsModelData.purgePlaylist(playlistsSelectionModel.selectedIndexes[idx])
            }
        }
    }

    function duplicate() {

        let container_uuids = []
        for (var i = 0; i < playlistsSelectionModel.selectedIndexes.length; ++i) {
            let index = playlistsSelectionModel.selectedIndexes[i]
            container_uuids.push(playlistsModelData.getRoleData(index, "uuidRole"))
        }
        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "duplicate_containers", {'container_uuids': container_uuids})
        ).then(function(result) {
        },
        function(__rr) {
            dialogHelpers.errorDialogFunc(
                "Duplicate Error",
                "An error occurred while duplicating the containers: " + __rr
            )
        })

    }

    function combine() {

        let container_uuids = []
        for (var i = 0; i < playlistsSelectionModel.selectedIndexes.length; ++i) {
            let index = playlistsSelectionModel.selectedIndexes[i]
            container_uuids.push(playlistsModelData.getRoleData(index, "uuidRole"))
        }
        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "combine_containers", {'container_uuids': container_uuids})
        ).then(function(result) {
        },
        function(__rr) {
            dialogHelpers.errorDialogFunc(
                "Combine Error",
                "An error occurred while combining the containers: " + __rr
            )
        })
    }

    function copySelectedNames() {
        let result = []
        for(let i =0;i<playlistsSelectionModel.selectedIndexes.length;i++) {
            result.push(playlistsModelData.getRoleData(playlistsSelectionModel.selectedIndexes[i], "nameRole"))
        }
        clipboard.text = result.join("\n")
    }

    function addPlaylistChoice() {
        dialogHelpers.textInputDialog(
            addPlaylist,
            "Add Playlist",
            "Enter a name for the new playlist.",
            the_session.getNextName("Playlist {}"),
            ["Cancel", "Add"])
    }

    function addSubsetChoice() {
        dialogHelpers.textInputDialog(
            addSubset,
            "Add Subset",
            "Enter a name for the new subset.",
            the_session.getNextName("Subset {}"),
            ["Cancel", "Add"])
    }

    function addSequenceChoice() {
        dialogHelpers.sequenceInputDialog(
            addTimeline,
            "Add Sequence",
            "New Sequence",
            the_session.getNextName("Sequence {}"),
            ["Cancel", "Add"],
            sessionRate.value)
    }

    function addContactSheetChoice() {
        dialogHelpers.textInputDialog(
            addContactSheet,
            "Add Contact Sheet",
            "Enter a name for the new contact sheet.",
            the_session.getNextName("Contact Sheet {}"),
            ["Cancel", "Add"])
    }

    function addDividerChoice() {
        dialogHelpers.textInputDialog(
            addDivider,
            "Add Playlist Divider",
            "Enter a name for the new divider.",
            the_session.getNextName("Divider {}"),
            ["Cancel", "Add"])
    }

    function bookmarkOnScreenMedia(note_category, note_colour, name) {

        Future.promise(
            helpers.pythonAsyncCallback("UtilityPythonPlugin", "bookmark_on_screen_media", {'note_category': note_category, 'note_colour': note_colour, 'name': name})
        ).then(function(result) {
        },
        function(__rr) {
            dialogHelpers.errorDialogFunc(
                "Add Bookmark Error",
                "An error occurred while adding the bookmark: " + __rr
            )
        })

    }

    // FIXME: tidy these selectUp/selectDown functions to avoid code duplication and improve readability.
    function selectUp() {

        let num_selected = filteredmediaModelData.selectedSourceIndexes.length
        if (!num_selected) return;

        let min_row = 1000000
        let max_row = -1000000
        for (let i = 0; i < filteredmediaModelData.selectedSourceIndexes.length; i++) {
            let row = filteredmediaModelData.sourceIndexToRow(filteredmediaModelData.selectedSourceIndexes[i])
            min_row = Math.min(row, min_row)
            max_row = Math.max(row, max_row)
        }

        let first_selected_row = filteredmediaModelData.sourceIndexToRow(filteredmediaModelData.selectedSourceIndexes[0])
        let last_selected_row = filteredmediaModelData.sourceIndexToRow(filteredmediaModelData.selectedSourceIndexes[num_selected-1])

        let selection = []

        if (last_selected_row <= first_selected_row) {
            if (min_row <= 0)
                return;
            // extend up
            for (let i = max_row; i >= min_row-1; --i) {
                var idx = filteredmediaModelData.rowToSourceIndex(i)
                selection.push(idx.model.getRoleData(idx, "uuidRole"))
            }
        } else {
            // shrink up
            for (let i = min_row; i <=  max_row-1; ++i) {
                var idx = filteredmediaModelData.rowToSourceIndex(i)
                selection.push(idx.model.getRoleData(idx, "uuidRole"))
            }
        }            

        mediaSelectionThingy.setMediaSelection(selection)
    }

    function selectDown() {

        let num_selected = filteredmediaModelData.selectedSourceIndexes.length
        if (!num_selected) return;

        let min_row = 1000000
        let max_row = -1000000
        for (let i = 0; i < filteredmediaModelData.selectedSourceIndexes.length; i++) {
            let row = filteredmediaModelData.sourceIndexToRow(filteredmediaModelData.selectedSourceIndexes[i])
            min_row = Math.min(row, min_row)
            max_row = Math.max(row, max_row)
        }

        let first_selected_row = filteredmediaModelData.sourceIndexToRow(filteredmediaModelData.selectedSourceIndexes[0])
        let last_selected_row = filteredmediaModelData.sourceIndexToRow(filteredmediaModelData.selectedSourceIndexes[num_selected-1])

        let selection = []

        if (last_selected_row >= first_selected_row) {
            if (max_row >= filteredmediaModelData.rowCount())
                return
            // extend down
            for (let i = min_row; i <= max_row+1; ++i) {
                var idx = filteredmediaModelData.rowToSourceIndex(i)
                selection.push(idx.model.getRoleData(idx, "uuidRole"))
            }
        } else {
            // shrink down
            for (let i = max_row; i >= min_row+1; --i) {
                var idx = filteredmediaModelData.rowToSourceIndex(i)
                selection.push(idx.model.getRoleData(idx, "uuidRole"))
            }
        }            

        mediaSelectionThingy.setMediaSelection(selection)

    }


}