#!/usr/bin/env python
# SPDX-License-Identifier: Apache-2.0

import numpy as np

from xstudio.core import AttributeRole, Uuid, FrameRate
from xstudio.core import actor_from_string, uuid_atom, URI
from xstudio.plugin import PluginBase
from xstudio.api.session import Container
from xstudio.api.session.playlist import Playlist
from xstudio.api.session.playlist.subset import Subset
from xstudio.api.session.playlist.contact_sheet import ContactSheet
from xstudio.api.session.playlist.timeline import Timeline
from xstudio.core import Uuid


# This plugin is intended to allow for various utility functions to be 
# implemented in Python. The first utility function is to allow for the
# setting of media flip/flop.

class UtilityPythonPlugin(PluginBase):
    """Python plugin for various utility functions."""

    def __init__(self, connection):
        """Initialize the utility plugin.

        """
        PluginBase.__init__(
            self,
            connection,
            name="UtilityPythonPlugin"
        )

        # Flip/Flop setting

        self.flip_flop_attr = self.add_attribute(
            attribute_name="Flip/Flop",
            attribute_value="None",
            attribute_role_data={
                "combo_box_options": ["None", "Flop", "Flip", "Flip/Flop"],
                "combo_box_options_enabled": [True, True, True, True],
            }
        )

        self.flip_flop_menu_id = self.insert_menu_item(
            menu_model_name="media_list_menu_",
            menu_text="Flip/Flop",
            menu_path="Media Settings",
            menu_item_position=1.0,
            attr_id=self.flip_flop_attr.uuid,
        )

        self.set_submenu_position(
            menu_model_name="media_list_menu_",
            submenu_path="Media Settings|Flip/Flop",
            menu_item_position=3.9)

        self.connect_to_ui()
        self.curr_val = "None"

    def menu_item_shown(self, menu_item_data, user_data):
        """Handle menu item shown event to update menu state.
        """
        shown_uuid = Uuid(menu_item_data["uuid"])

        # Always base the Auto label off the main selection
        media = self.connection.api.session.selected_media[0]
        # Update auto labels when menu is shown based on the current media metadata
        if shown_uuid == self.flip_flop_attr.uuid:
            matrix = media.transform_matrix
            flopped = matrix[0][0] < 0
            flipped = matrix[1][1] < 0
            self.curr_val = "None"
            if flopped and flipped:
                self.curr_val = "Flip/Flop"
            elif flopped:
                self.curr_val = "Flop"
            elif flipped:
                self.curr_val = "Flip"
            self.flip_flop_attr.set_value(self.curr_val)

    def attribute_changed(self, attribute, role):
        """Handle attribute changes.

        * Ignore changes that are not value changes.
        * Support batch changes when multiple media are selected
        """
        if role != AttributeRole.Value:
            return

        if attribute == self.flip_flop_attr:
            flip_flop_value = self.flip_flop_attr.value()
            if self.curr_val == flip_flop_value:
                return
            medias = self.connection.api.session.selected_media
            flip = flip_flop_value in ["Flip", "Flip/Flop"]
            flop = flip_flop_value in ["Flop", "Flip/Flop"]

            for media in medias:
                tr = media.transform_matrix
                tr[0] = [-abs(tr[0][0]) if flop else abs(tr[0][0]), tr[0][1], tr[0][2], tr[0][3]]
                tr[1] = [tr[1][0], -abs(tr[1][1]) if flip else abs(tr[1][1]), tr[1][2], tr[1][3]]
                media.transform_matrix = tr

    def load_audio_sync_ref(self, frame_rate):

        playlist = None
        for pl in self.connection.api.session.playlists:
            if pl.name == 'Audio Sync Reference':
                playlist = pl
        if not playlist:
            playlist = self.connection.api.session.create_playlist('Audio Sync Reference')[1]
        media = playlist.add_media(path=URI('xstudio://sync_test/{}fps_audio_sync_ref.refmedia'.format(int(frame_rate))))
        self.connection.api.session.viewed_container = playlist
        playlist.playhead_selection.set_selection([media.uuid])
        playlist.playhead.playing = True

    @staticmethod
    def __object_uuid_to_container_uuid(containers, items_uuids):
        return [item.uuid for item in containers if item.uuid in items_uuids]

    def remove_session_items(self, object_uuids):
        """Remove session items based on their UUIDs. Items
        can be playlists, subsets, contact sheets, timelines etc.

        Called from the UI (QML) layer when doing 'Remove' action
        on playlists

        Args:
            object_uuids (list(Uuid)): List of UUIDs of session items to remove.
        """
        container_uuids = self.__object_uuid_to_container_uuid(
            self.connection.api.session.containers,
            object_uuids)

        for uuid in container_uuids:
            self.connection.api.session.remove_container(uuid)

        for p in self.connection.api.session.playlists:
            container_uuids = self.__object_uuid_to_container_uuid(
                p.containers,
                object_uuids)
            print("Container UUIDs to be removed: ", p.containers[0].uuid, "Object UUIDs: ", object_uuids)

            for uuid in container_uuids:
                p.remove_container(uuid)

    def move_session_items(self, items_to_move, move_before_this_item):
        """Move session items within their parent container. This enables drag/drop
        reordering within the playlists panel. The UUIDs provided must be the IDs
        of session items parented to the same container - either the session itself
        or a playlist.

        Args:
            items_to_move (list): List of UUIDs of session items to move.
            move_before_this_item (str): UUID of the item before which to move the items.
        """

        # More than awkward! We need to get the container uuid
        # for the session items. A Playlist has two Uuids, it's
        # 'own' uuid and that of its container. Why? I don't know.
        object_uuids = [Uuid(a) if isinstance(a, str) else a for a in items_to_move]
        parent = None
        container_uuids = self.__object_uuid_to_container_uuid(
            self.connection.api.session.containers,
            object_uuids)
        if container_uuids:
            parent = self.connection.api.session
        else:
            for p in self.connection.api.session.playlists:
                container_uuids = self.__object_uuid_to_container_uuid(
                    p.containers,
                    object_uuids
                    )
                if container_uuids:
                    parent = p
                    break

        if not parent:
            raise ValueError("Parent container not found for the items to move.")

        if not move_before_this_item:
            target_uuid = Uuid()
        else:
            target_uuid = self.__object_uuid_to_container_uuid(
                parent.containers,
                [move_before_this_item]
            )
            if not target_uuid:
                raise ValueError("Target UUID not found for move_before_this_item.")
            target_uuid = target_uuid[0]
                
        for cuuid in container_uuids:
            parent.move_container(
                cuuid, target_uuid, False)

        return True            

    def set_viewed_container(self, container_uuid):
        """Set the viewed container in the backend."""
        self.connection.api.session.viewed_container = container_uuid

    def set_inspected_container(self, container_uuid):
        """Set the inspected container in the backend."""
        self.connection.api.session.inspected_container = container_uuid

    def load_media(self, media_urls):
        """Load media files into the session."""
        print ("Loading media:", media_urls)
        if not self.connection.api.session.inspected_container:
            self.connection.api.session.inspected_container = self.connection.api.session.create_playlist(
                name=self.connection.api.session.get_next_name("Playlist {}")
                )
        
        for path in media_urls:
            print ("path", self.connection.api.session.inspected_container, path)
            self.connection.api.session.inspected_container.add_media(URI(path))

    def add_selected_media_to_new_object(self, name, rate=None, object_type="Timeline", count=-1):
        """Add the inspected container's selected media to a new object of the specified type."""
        current_container = self.connection.api.session.inspected_container
        if not current_container:
            raise ValueError("No inspected container available.")

        selected_media = current_container.playhead_selection.selected_sources

        if isinstance(current_container, Playlist):
            parent_playlist = current_container
        elif isinstance(current_container, (Subset, ContactSheet, Timeline)):
            parent_playlist = current_container.parent_playlist
        else:
            raise ValueError(
                "Cannot create a " + object_type + " from container type "
                + str(current_container.type)
            )

        if object_type == "Playlist":
            playlist = self.connection.api.session.create_playlist(
                name=name
            )[1]
            for media in selected_media:
                playlist.add_media(media.duplicate())
            return True

        elif object_type == "Timeline":
            timeline_rate = rate if isinstance(rate, FrameRate) else FrameRate(float(rate))
            timeline = parent_playlist.create_timeline(
                name=name,
                with_tracks=False,
                rate=timeline_rate
            )[1]
            video_track = timeline.insert_video_track()

            for media in selected_media:
                timeline.add_media(media)
                video_track.insert_clip(media)

            return True
        elif object_type == "ContactSheet":
            if count == -1:
                contact_sheet = parent_playlist.create_contact_sheet(
                    name=name
                )[1]
                for media in selected_media:
                    contact_sheet.add_media(media)
            else:
                for i in range(0, len(selected_media), count):
                    contact_sheet = parent_playlist.create_contact_sheet(
                        name=self.connection.api.session.get_next_name(name + " {}")
                    )[1]
                    for media in selected_media[i:i+count]:
                        contact_sheet.add_media(media)
            return True
        elif object_type == "Subset":
            subset = parent_playlist.create_subset(
                name=name
            )[1]
            for media in selected_media:
                subset.add_media(media)

            return True
        else:
            raise ValueError("Unsupported object type: " + object_type)

        # Moved inside the Timeline check above

    def export_otio(self, timeline_uuid, path):
        """Load media files into the session."""

        try:
            # handle if path is a URL, extract the local file path
            from urllib.parse import unquote, urlparse
            path = unquote(urlparse(path).path)
        except:
            pass

        for pl in self.connection.api.session.playlists:
            for c in pl.containers:
                if c.uuid == timeline_uuid:
                    c.export_otio(path)

    def save_selected_playlists(self, path, playlist_uuids):
        """Load media files into the session."""
        self.connection.api.session.save_playlists(path, playlist_uuids)

    def duplicate_selected_media(self):
        """Duplicate the selected media in the session."""
        selection = self.connection.api.session.inspected_container.playhead_selection.selected_sources
        for media in selection:
            duplicate = media.duplicate()
            self.connection.api.session.inspected_container.add_media(duplicate)

    def relink_selected_media(self, path, loose=False):
        """Relink the selected media in the session."""
        print ("Relinking selected media to path:", path)
        selection = self.connection.api.session.inspected_container.playhead_selection.selected_sources
        if not isinstance(path,URI):
            path = URI(path)
        for media in selection:
            media.relink(path, loose)

    def delete_selected_media(self, uuids):
        """Delete the selected media in the session."""
        container = self.connection.api.session.inspected_container
        container.remove_media(uuids)

    def create_playlist(self, name, select=True):
        """Create a new playlist in the session."""
        pl = self.connection.api.session.create_playlist(name)[1]
        if select:
            self.connection.api.session.inspected_container = pl

    def handle_drag_drop(self, action, drop_data, target_session_object):
        """Handle a drag and drop operation."""
        if action == "import otio":
            self.import_otio(drop_data["text/uri-list"])
        if action == "into playlists":
            target = None
            if target_session_object:
                target = self.connection.api.session.get_container(target_session_object)
            if not target:
                self.connection.api.session.load_uris([URI(u) for u in drop_data["text/uri-list"]])
            #target.add_media_from_uris([URI(u) for u in drop_data["text/uri-list"]])
        print ("handle_drag_drop", action, drop_data, target_session_object)

    def import_otio(self, path):
        """Import an OTIO file into the session."""
        pl = self.connection.api.session.create_playlist("Imported OTIO")[1]        
        from urllib.parse import urlsplit
        pl.import_timeline(urlsplit(path).path)

    def rescan_media(self, media_uuids):
        """Rescan the specified media items in the session."""
        for media_uuid in media_uuids:
            media = self.connection.api.session.get_media(media_uuid)
            if media:
                media.rescan()

    def reorder_media_in_current_container(self, before_uuid, media_to_move_uuids):
        """Move the specified media items within the current insepected
        container."""
        from xstudio.core import move_media_atom
        container = self.connection.api.session.inspected_container
        if container:
            self.connection.send(container.remote, move_media_atom(), media_to_move_uuids, before_uuid if before_uuid is not None else Uuid())

    def invalidate_cache(self, media_uuids):
        """Invalidate the cache for the specified media items in the session."""
        for media_uuid in media_uuids:
            media = self.connection.api.session.get_media(media_uuid)
            if media:
                media.invalidate_cache(asynchronous=True)

    def decompose_media(self, container_uuid, media_uuids):
        """Decompose the specified media items in the session."""
        parent_playlist = None
        for playlist in self.connection.api.session.playlists:
            if playlist.uuid == container_uuid:
                parent_playlist = playlist
                break
            for container in playlist.containers:
                if container.uuid == container_uuid:
                    parent_playlist = playlist
                    break
            if parent_playlist:
                break
        if parent_playlist:
            parent_playlist.decompose_media(media_uuids)
        else:
            raise RuntimeError(f"Container with UUID {container_uuid} not found.")

    def sort_media_by_display_info_column(self, sort_column_idx, ascending):
        """Sort media by the specified display info column."""
        from xstudio.core import sort_by_media_display_info_atom
        container = self.connection.api.session.inspected_container
        if container:
            self.connection.send(container.remote, sort_by_media_display_info_atom(), sort_column_idx, ascending)

    def get_timeline_export_types(self):
        """Get the available timeline export types."""
        from opentimelineio import adapters
        return list(adapters.suffixes_with_defined_adapters(True, False))

    def save_session(self, path):
        """Save the current session to the specified path."""
        sz = self.connection.api.session.save_as(path)
        if not sz:
            raise RuntimeError(f"Failed to save session to {path}.")
        return path

    def get_bookmarks_on_container_media(self, container_uuids):
        """Get bookmarks for the specified container media."""
        r = set()
        for playlist in self.connection.api.session.playlists:
            for container in playlist.containers:
                if container.uuid in container_uuids:
                    for media in container.media:
                        bms = media.ordered_bookmarks()
                        for bookmark in bms:
                            r.add(bookmark.uuid)
            if playlist.uuid in container_uuids:
                for media in container.media:
                    bms = media.ordered_bookmarks()
                    for bookmark in bms:
                        r.add(bookmark.uuid)
        # todo - handle uuid conversion in json serialisation in C++
        return [str(r) for r in r]

    def bookmark_on_screen_media(self, note_category, note_colour, name):
        """Add a bookmark on the currently viewed media with the specified category and colour."""
        container = self.connection.api.session.viewed_container
        playhead = container.playhead
        bookmarks_manager = self.connection.api.session.bookmarks
        new_bookmark = bookmarks_manager.add_bookmark(target=playhead.on_screen_media)
        new_bookmark.category = note_category
        new_bookmark.colour = note_colour
        new_bookmark.start_frame = playhead.media_frame
        new_bookmark.end_frame = playhead.media_frame

    def move_or_copy_media_to_new_playlist(self, new_playlist_name, copy=True):
        container = self.connection.api.session.inspected_container
        selected_media = container.playhead_selection.selected_sources
        new_playlist = self.connection.api.session.create_playlist(new_playlist_name)[1]
        if copy:
            for media in selected_media:
                new_playlist.add_media(media.duplicate())
        else:
            for media in selected_media:
                container.remove_media(media, False) # do not destroy the media
                new_playlist.add_media(media)

    def add_playlist_child(self, target_uuid, container_type, name):
        target_playlist = None
        before=Uuid()
        into_playlist = False
        j = 0
        for playlist in self.connection.api.session.playlists:
            if playlist.uuid == target_uuid:
                target_playlist = playlist
                if j < len(self.connection.api.session.playlists) - 1:
                    before = self.connection.api.session.playlists[j + 1].uuid
                break
            j += 1
            for i in range(len(playlist.containers)):
                if playlist.containers[i].uuid == target_uuid:
                    target_playlist = playlist
                    if i < len(playlist.containers) - 1:
                        before = playlist.containers[i + 1].uuid
                    into_playlist = True
                    break
        if not target_playlist:
            raise RuntimeError(f"Playlist with UUID {target_uuid} not found.")
        if container_type == "ContainerDivider" and not into_playlist:
            self.connection.api.session.create_divider(name, before=before)
        else:
            target_playlist.create_child_container(name=name, container_type=container_type, before=before)

    def jump_to_media_frame(self, media_uuid, frame, frame_from_timecode):

        # check current viewed container first
        target_container = None
        m = self.connection.api.session.viewed_container.media
        for media in m:
            if media.uuid == media_uuid:
                target_container = self.connection.api.session.viewed_container
                break
        if not target_container:
            for c in self.connection.api.session.containers:
                for media in c.media:
                    if media.uuid == media_uuid:
                        target_container = c
                        break
                if target_container:
                    break
        if not target_container:
            raise RuntimeError(f"Media with UUID {media_uuid} not found in any container.")

        if self.connection.api.session.viewed_container != target_container:
            self.connection.api.session.viewed_container = target_container
        target_container.playhead_selection.set_selection([media_uuid])
        self.connection.api.app.active_viewport.playhead.position = int(frame)

    def duplicate_containers(self, container_uuids):
        """Duplicate the specified containers by their UUIDs."""
        
        # In case user has selected a playlist and some of its containers, we need to handle both separately.
        playlists_to_duplicate = []
        for pl in self.connection.api.session.playlists:
            if pl.uuid in container_uuids:
                playlists_to_duplicate.append(pl)

        for pl in playlists_to_duplicate:
            self.connection.api.session.duplicate_playlists(pl)

        for pl in self.connection.api.session.playlists:
            for c in pl.containers:
                if c.uuid in container_uuids:
                    pl.duplicate_container(c.uuid)

    def combine_containers(self, container_uuids):
        """Combine the specified containers by their UUIDs."""

        # In case user has selected a playlist and some of its containers, we need to handle both separately.
        playlists_to_combine = []
        for pl in self.connection.api.session.playlists:
            if pl.uuid in container_uuids:
                playlists_to_combine.append(pl)

        for pl in self.connection.api.session.playlists:
            child_containers_to_combine = []
            for c in pl.containers:
                if c.uuid in container_uuids:
                    child_containers_to_combine.append(c)
            if playlists_to_combine and child_containers_to_combine:
                raise RuntimeError("Cannot combine a playlist and subsets/contact sheets/timelines simultaneously.")
            if child_containers_to_combine:
                if len(child_containers_to_combine) == 1:
                    raise RuntimeError("Cannot combine a single container.")
                if any(isinstance(c, Timeline) for c in child_containers_to_combine):
                    raise RuntimeError("Cannot combine timelines.")
                if len({type(c) for c in child_containers_to_combine}) != 1:
                    raise RuntimeError("Cannot combine containers of different types.")
                pl.combine_containers(child_containers_to_combine)

        if playlists_to_combine:
            self.connection.api.session.merge_playlist(playlists_to_combine)

def create_plugin_instance(connection):
    """Create and return a plugin instance."""
    return UtilityPythonPlugin(connection)
