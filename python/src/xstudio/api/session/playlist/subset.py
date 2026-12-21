# SPDX-License-Identifier: Apache-2.0
from xstudio.core import Uuid, add_media_atom, actor, selection_actor_atom, get_media_atom
from xstudio.core import get_playlist_atom
from xstudio.api.session.container import Container
from xstudio.api.session.media.media import Media
from xstudio.api.session.playhead import Playhead, PlayheadSelection
from xstudio.api.auxiliary.json_store import JsonStoreHandler

class Subset(Container, JsonStoreHandler):
    """Subset object."""

    def __init__(self, connection, remote, uuid=None):
        """Create contactSheet object.

        Derived from Container.

        Args:
            connection(Connection): Connection object
            remote(object): Remote actor object

        Kwargs:
            uuid(Uuid): Uuid of remote actor.
        """
        Container.__init__(self, connection, remote, uuid)
        JsonStoreHandler.__init__(self, self)

    def add_media(self, media, before_uuid=Uuid()):
        """Add media to subset.

        Args:
            media(Media/Uuid/Actor): Media reference.

        Kwargs:
            before_uuid(Uuid/Container): Insert media before this uuid.

        Returns:
            media(Media): Media object.

        """
        if not isinstance(media, actor) and not isinstance(media, Uuid):
            media = media.uuid_actor()

        if not isinstance(before_uuid, Uuid):
            before_uuid = before_uuid.uuid

        result = self.connection.request_receive(self.remote, add_media_atom(), media, before_uuid)[0]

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
        """Get media in subset

        Returns:
            media(list[media]): Media
        """
        result = self.connection.request_receive(self.remote, get_media_atom())[0]
        return [Media(self.connection, i.actor, i.uuid) for i in result]

    @property
    def playhead_selection(self):
        """The actor that filters a selection of media from a playhead
        and passes to a playhead for playback.

        Returns:
            source(PlayheadSelection): Currently playing this.
        """
        result =  self.connection.request_receive(self.remote, selection_actor_atom())[0]
        return PlayheadSelection(self.connection, result)

    @property
    def parent_playlist(self):
        """Get the parent playlist of the ContactSheet/Subset object

        Returns:
            source(Playlist): Currently playing this.
        """
        from xstudio.api.session.playlist import Playlist
        result =  self.connection.request_receive(self.remote, get_playlist_atom())[0]
        return Playlist(self.connection, result)

    def remove_media(self, media, destroy=False):
        """Remove media from subset.

        Args:
            media(Media/Uuid or list of): Item to remove.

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
        from xstudio.core import remove_media_atom
        return self.connection.request_receive(self.remote, remove_media_atom(), media_list)[0]
