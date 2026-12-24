# SPDX-License-Identifier: Apache-2.0
from xstudio.core import get_playhead_atom, get_media_atom, get_container_atom
from xstudio.core import Uuid, create_session_object_atom, add_media_atom
from xstudio.core import move_container_atom, remove_container_atom, type_atom, parse_posix_path
from xstudio.core import create_divider_atom, media_rate_atom, URI, FrameRate
from xstudio.core import remove_media_atom, VectorUuid, move_media_atom, get_playhead_atom, selection_actor_atom
from xstudio.core import convert_session_object_atom, duplicate_container_atom
from xstudio.core import reflag_container_atom, expanded_atom, session_atom, copy_media_atom
from xstudio.core import FrameList, FrameRate, MediaType, UuidActorVec, UuidActor

from xstudio.api.session.container import Container
from xstudio.api.session.playhead.playhead import Playhead
from xstudio.api.session.playhead.playhead_selection import PlayheadSelection
from xstudio.api.session.media.media import Media
from xstudio.api.session.playlist.subset import Subset
from xstudio.api.session.playlist.contact_sheet import ContactSheet
from xstudio.api.session.playlist.timeline import Timeline
from xstudio.api.auxiliary import NotificationHandler
from xstudio.api.auxiliary.json_store import JsonStoreHandler

import json
from pathlib import Path

class Playlist(Container, NotificationHandler, JsonStoreHandler):
    """Playlist object."""

    def __init__(self, connection, remote, uuid=None):
        """Create Playlist object.

        Derived from Container.

        Args:
            connection(Connection): Connection object
            remote(object): Remote actor object

        Kwargs:
            uuid(Uuid): Uuid of remote actor.
        """
        Container.__init__(self, connection, remote, uuid)
        NotificationHandler.__init__(self, self)
        JsonStoreHandler.__init__(self, self)

    @property
    def playhead(self):
        """Get playhead.

        Returns:
            playhead(Playhead): Playhead attached to playlist.
        """
        result = self.connection.request_receive(self.remote, get_playhead_atom())[0]

        return Playhead(self.connection, result.actor, result.uuid)


    def add_media_list(self, path, recurse=False, media_rate=None):
        """Add media from path.

        Args:
            path(str/URI): path to collect media from.

        Kwargs:
            recurse(bool): Recursively scan path
            media_rate(FrameRate): Frame rate for rateless media.

        Returns:
            media(list[Media]): Media found.
        """

        if not isinstance(path, URI):
            path = URI("file:///" + path)

        if not isinstance(media_rate, FrameRate):
            result = self.connection.request_receive(self.remote, add_media_atom(), path, recurse, Uuid())[0]
        else:
            result = self.connection.request_receive(self.remote, add_media_atom(), path, recurse, media_rate, Uuid())[0]

        return [Media(self.connection, i.actor, i.uuid) for i in result]

    def add_media_with_audio(self, image_path, audio_path, audio_offset=0):
        """Add media pair from path.

        Args:
            image_path(str/URI): path to collect image from.
            audio_path(str/URI): path to collect audio from.
        Kwargs:
            audio_offset(int): Offset audio by audio_offset frames.

        Returns:
            media(Media): Media.
        """
        if isinstance(image_path, URI):
            result = self.connection.request_receive(self.remote, add_media_atom(), image_path, False, Uuid())[0][0]
        else:
            ppp = parse_posix_path(image_path)

            if not str(ppp[1]):
                result = self.connection.request_receive(self.remote, add_media_atom(), image_path, ppp[0], Uuid())[0]
            else:
                result = self.connection.request_receive(self.remote, add_media_atom(), image_path, ppp[0], ppp[1], Uuid())[0]

        media = Media(self.connection, result.actor, result.uuid)
        audiosource = media.add_media_source(audio_path)
        if audiosource:
            audio_mr = audiosource.media_reference
            if audio_offset != 0 or audio_mr.timecode().frames() == 0:
                # to line up audio and image sources on their respective first
                # frames their timecodes should match
                image_tc = media.media_source().media_reference.timecode()
                audio_mr.set_offset(audio_offset)
                audio_mr.set_timecode(image_tc)
                audiosource.media_reference = audio_mr

            media.set_media_source(audiosource, MediaType.MT_AUDIO)

        return media

    def add_media(self, media_item=None, path=None, frame_list=None, before_uuid=Uuid()):
        """Add media from path.

        Args:
            media_item(Media): (optional) media item to add or ....
            path(str/URI): path to collect media from.
            frame_list(FrameList): frame range for media.
            before_uuid(Uuid): (optional) insert media before this UUID.

        Returns:
            media(Media): Media.
        """

        if isinstance(media_item, URI):
            # support calling add_media(URI) directly
            path = media_item
            media_item = None

        if media_item is not None:
            self.connection.request_receive(self.remote, add_media_atom(), UuidActor(media_item.uuid, media_item.remote), before_uuid)
            return [media_item]
        if isinstance(path, URI):
            result = self.connection.request_receive(self.remote, add_media_atom(), path, False, before_uuid)[0]
        else:
            ppp = parse_posix_path(path)
            name = Path(path).name.split(".", 1)[0] # this is to match what happens internally with a URI above

            if not str(ppp[1]) and frame_list is None:
                result = self.connection.request_receive(self.remote, add_media_atom(), name, ppp[0], before_uuid)[0]
            else:
                result = self.connection.request_receive(
                    self.remote, add_media_atom(), name, ppp[0], ppp[1] if frame_list is None else frame_list, before_uuid
                )[0]

        if isinstance(result, UuidActorVec):
            r = [Media(self.connection, i.actor, i.uuid) for i in result]
            if len(r) == 1:
                return r[0]
            return r
        return Media(self.connection, result.actor, result.uuid)

    def add_media_from_uris(self, uris, before_uuid=Uuid()):
        """Add media from a list of URIs.

        Args:
            uris(list[URI]): List of URIs to add media from.
            before_uuid(Uuid): (optional) insert media before this UUID.

        Returns:
            media(list[Media]): Added media items.
        """
        _uris = [URI(u) if not isinstance(u, URI) else u for u in uris]
        result = self.connection.request_receive(self.remote, add_media_atom(), _uris)[0]
        r = [Media(self.connection, i.actor, i.uuid) for i in result]
        if len(r) == 1:
            return r[0]
        return r

    @property
    def media(self):
        """Get media.

        Returns:
            media(list[Media]): media in playlist.
        """
        result = self.connection.request_receive(self.remote, get_media_atom())[0]
        return [Media(self.connection, i.actor, i.uuid) for i in result]

    @property
    def containers(self):
        """Get containers.

        Returns:
            containers(list[Subset/Timeline/ContactSheet]): containers in playlist.
        """

        result = self.connection.request_receive(self.remote, get_container_atom(), True)[0]
        # vector of uuidactors
        _containers = []
        # need to determine type..
        for i in result:
            # send request to actor to get type..
            actor_type = self.connection.request_receive(i.actor, type_atom())[0]
            if actor_type == "Subset":
                _containers.append(Subset(self.connection, i.actor, i.uuid))
            elif actor_type == "ContactSheet":
                _containers.append(ContactSheet(self.connection, i.actor, i.uuid))
            elif actor_type == "Timeline":
                _containers.append(Timeline(self.connection, i.actor, i.uuid))
            else:
                _containers.append(Container(self.connection, i.actor, i.uuid))

        return _containers

    def get_container(self, src):
        """Get container from tree.

        Args:
            src(Item/Uuid): Item to find.

        Returns:
            Container: Returns result.
        """
        if not isinstance(src, Uuid):
            src = src.uuid

        result = self.connection.request_receive(self.remote, get_container_atom(), src)[0]
        actor_type = self.connection.request_receive(result.actor, type_atom())[0]
        container_types = {
            "Subset": Subset,
            "ContactSheet": ContactSheet,
            "Timeline": Timeline
        }
        return container_types.get(actor_type, Container)(
            self.connection, result.actor, result.uuid)

    def create_playhead(self):
        """Create new playhead.

        Returns:
            playhead(Playhead): Returns playhead
        """
        result = self.connection.request_receive(self.remote, get_playhead_atom())[0]
        return Playhead(self.connection, result.actor, result.uuid)

    def create_divider(self, name="New Divider", before=Uuid(), into=False):
        """Create new divider.

        Kwargs:
            name(str): Name of new divider
            before(Uuid): Insert before this item.
            into(bool): Insert into this container (not used).

        Returns:
            divider(Container): Returns container.
        """

        if not isinstance(before, Uuid):
            before = before.uuid

        uuid =  self.connection.request_receive(self.remote, create_divider_atom(), name, before, into)[0]
        result =  self.connection.request_receive(self.remote, get_container_atom(), uuid)[0]

        return Container(self.connection, result.actor, result.uuid)

    def reflag_container(self, flag, container):
        """Reflag container in tree.

        Args:
            flag(str): New flag.
            container(Container/Uuid): Item to reflag.

        Returns:
            success(bool): Returns result.
        """
        if not isinstance(container, Uuid):
            container = container.uuid

        return self.connection.request_receive(self.remote, reflag_container_atom(), flag, container)[0]

    def duplicate_container(self, container, before=Uuid()):
        """Duplicate container in tree.

        Args:
            container(Container/Uuid): Item to duplicate.

        Returns:
            success(bool): Returns result.
        """
        if not isinstance(container, Uuid):
            container = container.uuid
        if not isinstance(before, Uuid):
            before = before.uuid

        # result is a UuidActorVector of length 1.
        r = self.connection.request_receive(self.remote, duplicate_container_atom(), container, before)[0][0]

    def combine_containers(self, containers):
        """Combine the specified containers by their UUIDs.

        Args:
            containers(list(Subset/Container)): List of container objects of the same type(Subset or Container). 
            The first container in the list will be cloned and used as the base for the combination.

        Returns:
            container(Subset/Container): Returns result.
        """

        # clone the first container
        self.duplicate_container(containers[0])
        new_container = self.containers[-1]
        new_container.name = ' / '.join([n.name for n in containers]) + ' (Combined)'
    
        for c in containers[1:]:
            if type(c) != type(new_container):
                raise TypeError("All containers must be of the same type")
            media = c.media
            current_media = [cm.uuid for cm in new_container.media]
            for m in media:
                if m.uuid not in current_media:
                    new_container.add_media(m)
        return new_container


    def move_container(self, src, before=Uuid(), into=False):
        """Move container in tree.

        Args:
            src(Container/Uuid): Item to move.

        Kwargs:
            before(Uuid): Insert before this item.
            into(bool): Insert into this container (not used).

        Returns:
            success(bool): Returns result.
        """
        if not isinstance(src, Uuid):
            src = src.uuid
        if not isinstance(before, Uuid):
            before = before.uuid

        return self.connection.request_receive(self.remote, move_container_atom(), src, before, into)[0]

    def remove_container(self, src):
        """Remove container from tree.

        Args:
            src(Container/Uuid): Item to remove.

        Returns:
            success(bool): Returns result.
        """
        if not isinstance(src, Uuid):
            src = src.uuid

        return self.connection.request_receive(self.remote, remove_container_atom(), src)[0]

    def create_subset(self, name="Subset", before=Uuid()):
        """Create new subset.

        Kwargs:
            name(str): Name of new subset
            before(Uuid): Insert before this item.

        Returns:
            subset(Uuid,Subset): Returns container Uuid and Subset.
        """
        if not isinstance(before, Uuid):
            before = before.uuid

        result = self.connection.request_receive(self.remote, create_session_object_atom(), "Subset", name, before)[0]

        return (result[0], Subset(self.connection, result[1].actor, result[1].uuid))

    def import_timeline(self, path, name=None, before=Uuid()):
        """Create new timeline from otio.

        Args:
            path(str): Path to otio.

        Kwargs:
            name(str): Name of new timeline
            before(Uuid): Insert before this item.

        Returns:
            timeline(Uuid,Timeline): Returns container Uuid and Timeline.
        """
        return import_timeline_from_file(self, path, name, before)


    def create_timeline(self, name="Timeline", before=Uuid(), with_tracks=True, rate=None):
        """Create new timeline.

        Kwargs:
            name(str): Name of new timeline
            before(Uuid): Insert before this item.
            with_tracks(bool): Add default tracks.
            rate(FrameRate): Timeline frame rate. Uses the playlist rate when omitted.

        Returns:
            timeline(Uuid,Timeline): Returns container Uuid and Timeline.
        """
        if not isinstance(before, Uuid):
            before = before.uuid

        if rate is None:
            result = self.connection.request_receive(
                self.remote,
                create_session_object_atom(),
                "Timeline",
                name,
                before,
                with_tracks
            )[0]
        else:
            result = self.connection.request_receive(
                self.remote,
                create_session_object_atom(),
                "Timeline",
                name,
                rate,
                before,
                with_tracks
            )[0]

        return (result[0], Timeline(self.connection, result[1].actor, result[1].uuid))

    def create_contact_sheet(self, name="ContactSheet", before=Uuid()):
        """Create new contact sheet.

        Kwargs:
            name(str): Name of new contact sheet
            before(Uuid): Insert before this item.

        Returns:
            subset(Uuid,ContactSheet): Returns container Uuid and contact sheet.
        """
        if not isinstance(before, Uuid):
            before = before.uuid

        result = self.connection.request_receive(self.remote, create_session_object_atom(), "ContactSheet", name, before)[0]
        return (result[0], ContactSheet(self.connection, result[1].actor, result[1].uuid))

    def create_child_container(self, name, container_type, before=Uuid()):
        """Create new child container.

        Kwargs:
            name(str): Name of new child container
            container_type(str): Type of new child container (e.g., "Subset", "ContactSheet", "Timeline")
            before(Uuid): Insert before this item.

        Returns:
            container(Subset/ContactSheet/Timeline): Returns container Uuid and child container.
        """
        if not isinstance(before, Uuid):
            before = before.uuid

        result = self.connection.request_receive(self.remote, create_session_object_atom(), container_type, name, before)
        if container_type == "Subset":
            return Subset(self.connection, result[1])
        elif container_type == "ContactSheet":
            return ContactSheet(self.connection, result[1])
        elif container_type == "Timeline":
            return Timeline(self.connection, result[1])
    
        return result

    @property
    def media_rate(self):
        """Get new media rate.

        Returns:
            media_rate(core.FrameRate): Media rate to use for rateless media.
        """
        return self.connection.request_receive(self.remote, media_rate_atom())[0]

    @media_rate.setter
    def media_rate(self, x):
        """Set media_rate.

        Args:
            media_rate(core.FrameRate): Set media_rate.
        """
        self.connection.send(self.remote, media_rate_atom(), x)

    @property
    def playhead_selection(self):
        """The actor that filters a selection of media from a playhead
        and passes to a playhead for playback.

        Returns:
            source(PlayheadSelection): Currently playing this.
        """
        result =  self.connection.request_receive(self.remote, selection_actor_atom())[0]
        return PlayheadSelection(self.connection, result)

    def remove_media(self, media, destroy=True):
        """Remove media from playlist.

        Args:
            media(Media/Uuid or list of): Item to remove.
            destroy(bool): Whether to destroy the media.

        Returns:
            success(bool): Returns result.
        """
        media_list = []

        if isinstance(media, Media):
            media_list = [media.uuid]
        elif isinstance(media, Uuid):
            media_list = [media]
        elif isinstance(media, list):
            for m in media:
                if isinstance(m, Media):
                    media_list.append(m.uuid)
                else:
                    media_list.append(m)

        return self.connection.request_receive(self.remote, remove_media_atom(), media_list, destroy)[0]
        
    def clear(self):
        """Clear the playlist of all media

        Returns:
            success(bool): Returns result.
        """
        if len(self.media):
            return self.remove_media(self.media)
        return False

    def move_media(self, media, before=Uuid()):
        """Move media in tree.

        Args:
            media(Media/Uuid): Media to move.

        Kwargs:
            before(Uuid): Insert before this item.

        Returns:
            success(bool): Returns result.
        """
        if isinstance(media, Media):
            media = media.uuid

        if isinstance(before, Media):
            before = before.uuid

        return self.connection.request_receive(self.remote, move_media_atom(), media, before)[0]

    def copy_media(self, media, before=Uuid()):
        """Copy media into playlist.

        Args:
            media(Media/Uuid): Media to copy.

        Kwargs:
            before(Uuid): Insert before this item.

        Returns:
            success(UuidList): Returns result.
        """

        # get session actor..
        #
        if isinstance(before, Media):
            before = before.uuid

        media_list = []

        if isinstance(media, Media):
            media_list.append(media.uuid)

        if isinstance(media, Uuid):
            media_list.append(media)

        if isinstance(media, list):
            for m in media:
                if isinstance(m, Media):
                    media_list.append(m.uuid)
                else:
                    media_list.append(m)

        session = self.connection.request_receive(self.remote, session_atom())[0]

        uuids = self.connection.request_receive(session, copy_media_atom(), self.uuid, VectorUuid(media_list), True, before, False)[0]

        current_media = self.media
        new_media = []

        for u in uuids:
            for m in current_media:
                if m.uuid == u:
                    new_media.append(m)
                    break


        return new_media

    def convert_to_subset(self, src, name="Converted", before=Uuid()):
        """Convert src to Subset.

        Args:
            src(Container/Uuid): Container to convert.

        Kwargs:
            name(str): Name of new item.
            before(Uuid): Insert before this item.

        Returns:
            subset(Uuid,Subset): Returns container Uuid and subset.
        """
        if not isinstance(before, Uuid):
            before = before.uuid

        if isinstance(src, Container):
            src = src.uuid

        result = self.connection.request_receive(self.remote, convert_session_object_atom(), "Subset", src, name, before)[0]

        return (result[0], Subset(self.connection, result[1].actor, result[1].uuid))

    def convert_to_contact_sheet(self, src, name="Converted", before=Uuid()):
        """Convert src to ContactSheet.

        Args:
            src(Container/Uuid): Container to convert.

        Kwargs:
            name(str): Name of new item.
            before(Uuid): Insert before this item.

        Returns:
            subset(Uuid,ContactSheet): Returns container Uuid and subset.
        """
        if not isinstance(before, Uuid):
            before = before.uuid

        if isinstance(src, Container):
            src = src.uuid

        result = self.connection.request_receive(self.remote, convert_session_object_atom(), "ContactSheet", src, name, before)[0]
        return (result[0], ContactSheet(self.connection, result[1].actor, result[1].uuid))

    def convert_to_timeline(self, src, name="Converted", before=Uuid()):
        """Convert src to Timeline.

        Args:
            src(Container/Uuid): Container to convert.

        Kwargs:
            name(str): Name of new item.
            before(Uuid): Insert before this item.

        Returns:
            subset(Uuid,Timeline): Returns container Uuid and subset.
        """
        if not isinstance(before, Uuid):
            before = before.uuid

        if isinstance(src, Container):
            src = src.uuid

        result = self.connection.request_receive(self.remote, convert_session_object_atom(), "Timeline", src, name, before)[0]
        return (result[0], Timeline(self.connection, result[1].actor, result[1].uuid))

    @property
    def expanded(self):
        """Expanded.

        Returns:
            expanded(bool): Playlist expanded state (whether it's subsets, timelines are visible
            in the playlists panel)
        """

        return self.connection.request_receive(self.remote, expanded_atom())[0]

    @expanded.setter
    def expanded(self, is_expanded):
        """Set playlist expanded state

        Args:
            is_expanded(bool): Expanded state

        Returns:
            None

        """
        self.connection.request_receive(self.remote, expanded_atom(), is_expanded)

    def decompose_media(self, media_uuids):
        """Decompose the specified media items in the playlist.
        Args:
            media_uuids(list): List of media UUIDs to decompose.
        Returns:
            None    
        """
        from xstudio.core import decompose_atom
        for m in self.media:
            if m.uuid in media_uuids:
               self.connection.send(
                   self.remote,
                   decompose_atom(),
                   m.uuid
               )


from xstudio.api.auxiliary.otio import import_timeline_from_file
