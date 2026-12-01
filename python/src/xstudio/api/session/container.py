# SPDX-License-Identifier: Apache-2.0
from xstudio.api.auxiliary.helpers import get_name, set_name, get_version
from xstudio.api.auxiliary.helpers import get_uuid, get_type, get_event_group
from xstudio.api.auxiliary import ActorConnection
from xstudio.core import UuidActor

class Container(ActorConnection):
    def __init__(self, connection, remote, uuid=None):
        """Create Container object.

        Args:
            connection(Connection): Connection object
            remote(actor): Remote actor object

        Kwargs:
            uuid(Uuid): Uuid of remote actor.
        """
        ActorConnection.__init__(self, connection, remote)
        self._uuid = uuid
        self._type = None
        self._version = None

    def uuid_actor(self):
        """Return as a UuidActor."""
        return UuidActor(self.uuid, self.remote)

    def add_event_callback_function(self, callback_function):
        """Set a callback that will be called whenever the Container sends
        a message to its event group
        Args:
            callback_function(function): Callback function

        Returns:
            uuid(Uuid): A unique ID for the cinternal allback handler. Use to
            remove the callback
        """
        return self.connection.link.add_message_callback(
            self.group, callback_function
            )

    def remove_event_callback_function(self, callback_id):
        """Remove a callback that was set-up to get event messages from the
        container
        Args:
            callback_id(Uuid): Callback ID
        """
        self.connection.link.remove_message_callback(
            self.group, callback_id
            )

    @property
    def name(self):
        """Get container name

        Returns:
            name(str): Name of actor container.
        """
        return get_name(self.connection, self.remote)

    @property
    def group(self):
        """Get container group

        Returns:
            group(actor): Event group of actor.
        """
        return get_event_group(self.connection, self.remote)

    @name.setter
    def name(self, x):
        """Set container name.

        Args:
            name(str): New name.
        """
        set_name(self.connection, self.remote, x)

    @property
    def version(self):
        """Get container version

        Returns:
            version(str): Version of actor container.
        """
        if not self._version:
            self._version = get_version(self.connection, self.remote)
        return self._version

    @property
    def type(self):
        """Get container type

        Returns:
            type(str): Type of actor container.
        """
        if not self._type:
            self._type = get_type(self.connection, self.remote)
        return self._type

    @property
    def uuid(self):
        """Get container uuid

        Returns:
            uuid(Uuid): Uuid of actor container.
        """
        if not self._uuid:
            self._uuid = get_uuid(self.connection, self.remote)
        return self._uuid
