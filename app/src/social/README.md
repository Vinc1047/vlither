# Vlither social service

`social_service` is the application-facing boundary. UI code reads a const
`social_snapshot` and submits typed `social_command` values. Providers own
mutations, validation, permission checks and popularity policy. `revision`
changes when cached data changes; `poll` is the place to commit future HTTP
responses and websocket events on the application thread. Commands must not
block the frame loop. A remote provider may acknowledge that a request was
queued and subsequently publish success/error state through the cache.

The only provider is the remote one in `remote_social_service.c`, which talks
to the server named in `app/res/config/social_server.cfg`. Gameplay initialization
never waits for it. All relationships use IDs rather than nicknames or
handles. The existing nickname visibility Friends and Rivals settings are
independent.

Accounts are issued by the server. One session token per server is stored per
Windows user in the hidden `%LOCALAPPDATA%\.vlither` folder (`~/.vlither` elsewhere),
protected with Windows DPAPI, so every copy of the app folder shares the same
logins. Game configuration (`user.dat`) stays in the app folder.

The former offline mock provider is no longer part of the game. It survives
only as a test fixture in `tests/fixtures/` (`mock_social_service.c` and its
`social_mock.json` seed), where it feeds the service and UI tests.

Memberships support multiple teams. Suspensions use UTC timestamps:
`0` = active, `-1` = indefinite, positive timestamp = expiration. Creator
membership cannot be removed or suspended. Admins can review applications and
moderate Members; only Creators can promote/demote Admins. Invitation policy
is configurable per team by its Creator. The provider repeats every permission
check regardless of which UI buttons are enabled.

Skin popularity is provider-supplied; the UI sorts that value, date or name.
Repository skin codes use the existing custom-skin character format and can
be loaded into the editor.

The community Slither leaderboard client has its own module and cached data
and does not supply social presence or account identity. Its integration is
still awaiting the separately deferred network diagnosis.

## Verification

From the WSL repository root:

```
bash tests/run_social_tests.sh
bash tests/run_social_ui_test.sh
```

The first runs service workflow tests against the mock fixture on Linux with
ASan/UBSan and as a native Windows executable. The second uses the compiled
Windows ImGui objects to render all social windows without a GPU at two window
sizes and in Real/offline mode. It requires a Windows debug build first.

## Country flags

The server resolves the country a player connects from and sends its ISO code
with the profile unless the player enabled "Hide my country". The lookup table
is embedded in the server binary (`backend/geoip.bin.gz`); it is built by
`backend/tools/update_geoip.py` from the CC0 `geo-whois-asn-country` data of
ip-location-db (https://github.com/sapics/ip-location-db). Refresh it now and
then, since address ranges move between countries.

`app/res/textures/flags.png` is an atlas of the public-domain famfamfam flag icons by
Mark James (http://www.famfamfam.com/lab/icons/flags/): a 26x26 grid indexed
by the two letters of the country code, 18x13 pixels per cell. Codes without
a flag show the "?" tile. Country names are the `COUNTRY_XX` language keys.
