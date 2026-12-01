# SPDX-License-Identifier: Apache-2.0
import xstudio

def test_session_playlists(spawn):
    pls = spawn.api.session.playlists
    assert len(pls) == 0

def test_session_create_remove_playlist(spawn):
    s = spawn.api.session
    (uuid, pl) = s.create_playlist("TEST")
    pls = s.playlists
    assert len(pls) == 1
    s.remove_container(uuid)
    pls = s.playlists
    assert len(pls) == 0

def test_session_create_remove_divider(spawn):
    s = spawn.api.session
    div = s.create_divider("TEST")
    assert div.name == "TEST"
    assert len(s.containers) > 0

    s.rename_container("TEST2", div)

    div = s.get_container(div)
    assert div.name == "TEST2"

    s.remove_container(div)

    assert len(s.containers) == 0

def test_session_move_playlist(spawn):
    s = spawn.api.session

    (uuid1, pl1) = s.create_playlist("TEST1")
    (uuid2, pl2) = s.create_playlist("TEST2", uuid1)

    children = s.containers
    assert len(children) == 2
    assert children[0].name == "TEST2"
    assert children[0].uuid == uuid2
    assert children[0].uuid == pl2.uuid
    assert children[1].name == "TEST1"

    s.move_container(children[1], children[0])
    assert s.containers[0].name == "TEST1"

    s.remove_container(uuid1)
    s.remove_container(uuid2)
    assert len(s.playlists) == 0
    assert len(s.containers) == 0
