# Changelog

Notable changes to the OnlyWorlds SDK for Unreal. Format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/); this project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

**Where it stands.** 0.36.1 is the latest release. `onlyworlds-unreal-0.36.1.zip`, on the repository's Releases page,
holds the plugin folder to drop into a project's `Plugins/`, as source the project compiles; the [README](README.md)
has the install and a first run. What a game can do with it: open a world on disk (a world folder, an `.owworld`
file, or the one-file export onlyworlds.com hands a world's owner) and read its elements of all 22 types as Blueprint structs; read and write a world over the onlyworlds.com API
from Blueprint nodes, which answer JSON text, and from C++; let a player sign in with their OnlyWorlds account and
read their own worlds; change a world's own settings, and make a new world on an account with a token that reaches the whole account (a game's own sign-in reads worlds only, and the server refuses it there); hold a world from the API and keep it current by the change feed, or let the server keep its place in that feed; open an `ow://` link clicked
outside the game inside it while it runs; let a player join a world by an invite link, on Blueprints too; propose changes the world's owner accepts or declines in the game; save an element it read, sending only the fields that changed; set an element's image and attach files to it; stop a call in flight (a long upload, an export, a sync) from a Cancel button or when a level ends, and then let go of the client safely; ask what links to an element; tell a world's own fields from the keys the server adds; and read a world it holds without a
server (as a graph, as
map geometry, by its own calendar, as one reader may see it; its best first view, the names of its elements in a line
of prose, a Character's recorded game runs, its strand and its report threads), each reader giving the same answers as the other
OnlyWorlds SDKs on a shared set of test cases. Built and tested on Unreal Engine 5.8, Win64. The entries below are in
the detail a maintainer needs; the history before this file is in the git log.

## [Unreleased]

## [0.36.1] - 2027-01-02

Private records stay home when a world is packed, also where their list is spelled in another letter case.

### Fixed

- **A world whose list of records is called `records/records.json` is no longer packed with its private records in it.** A
  world folder can keep a list of what made its records, `records/RECORDS.json`, and mark some of them private; a pack
  leaves those out. The name is read as written. Spelled in another letter case (`records.json`, `Records.json`) the list
  was not found, nothing counted as private, and **every record went along**, in a copy and in a share, from 0.1.0 to
  0.36.0. Does your world have such a list, and is it spelled that way? Then look what is in a file you handed on: an
  `.owworld` is a zip, and any zip tool lists its files. A list called `RECORDS.json` was always followed.

  Now the pack is refused and nothing is written: `PackWorldFolder`, `ShareWorldFolder`, `PackToFile` and `ShareToFile`
  answer false, in C++ `OWWorldArchive::PackWorld`, `PackFolder` and `Pack` and `OWWorld::Pack` are not `ok`, and the message
  gives the cause, `name_case`, and the file: "records/records.json has to be called RECORDS.json". Rename it and pack
  again. In C++ `include_private` true, which asks for the private records too, packs the world as it is. A file of that
  name deeper down (`records/open/records.json`) is no such list. Opening a world, and `WriteFolder`, which writes a world
  back whole with its private records, do what they did.

## [0.36.0] - 2027-01-02

What goes along when you hand a world to somebody else now follows the standard's rules, and the ways a file could carry
more than you meant are closed: read the first entries below if you have handed one on. A minor release because it adds
public API. Nothing you call is renamed.

### Fixed

- **A share no longer carries what it should have left at home.** A share is a world file made for somebody else
  (`bAsShare` on `PackWorldFolder` and `PackToFile`, `include_hidden` false in C++). **Have you handed on one made by any
  version from 0.3.0 to 0.35.0?** Then look what is in it: an `.owworld` is a zip, and any zip tool lists its files.
  - **Pictures**: every share carried all of `media/`, so also a picture that only a hidden element shows, or one a Map had
    before its picture was replaced. Now a file of `media/` goes in only when something that travels names it: its path in
    `world.json` or in an element (`media/gate.png`, percent-encoded or not), or a Map by its `image_media_id`.
  - **Files that are no part of the world**: a share made from a world you opened from an `.owworld` file (`PackToFile`), or
    in C++ from files you handed over (`PackWorld`, `OWWorld::FromFiles`), also carried any file beside the world's own and
    any tool's folder whose name begins with a dot (`.atlas/`), when the source held them. Such a folder can keep whole copies
    of hidden elements. A share made from a folder on disk never did. Private records stayed out of every share, as they
    should.
  - **The `api` block of `world.json`**, which can hold a key, went into a share when C++ asked for both (`keep_api` true and
    `include_hidden` false). A share leaves it out now whatever `keep_api` says; a copy keeps it when asked, as before.
- **Two files with one id, neither hidden**: a share left out both. Now the one the reader serves goes in and the other
  stays out. When either is hidden, neither goes in, as before.

These are the standard's rules for a file made for somebody else
([Handing a world on](https://github.com/OnlyWorlds/schema-dist#handing-a-world-on)), and its 40 cases are run through each
way to make one. A copy, a pack for yourself, still holds the hidden elements and all of `media/`.

- **A copy made from memory no longer takes along files that are not the world's.** `PackToFile` on a world you opened from
  an `.owworld` file, and in C++ `PackWorld` and `OWWorld::Pack` on files you handed over, packed every file they were given,
  **an `.env` beside the world included**, from 0.1.0 to 0.35.0. A world opened from a folder never took one along, nor did
  `PackWorldFolder`. Did you hand on a file made that way, with an `.env` among the files you packed or in the `.owworld` you
  opened? Then whoever has the file has the `.env`: change the keys in it. Now a copy holds `world.json`, `elements/`,
  `spatial/`, `media/` and `records/`, and a tool's dot-folder (`.atlas/`) when it is among the files. `PackFiles` still
  writes what it is given.
- **`OWFrame::MapImage` shows the picture the Map holds.** It took the first `.png` in the Map's folder under `media/`, which
  can be one replaced since. Now the picture `image_media_id` names comes first, or, when Unreal does not decode
  it (a `.webp`), the `.png` of the same name beside it. Where there is neither, the first `.png` is taken as before.

### Added

- **`ShareWorldFolder` and `UOWWorld::ShareToFile`**: make a share and learn what stayed out of it. Their `FOWShareReport`
  names the hidden elements' files, the files that were read as no element, and the media nothing in the share names. In C++
  the last are `OWPacked::media_left_out`. `bAsShare` on the older nodes makes the same file and says it in the log.

### Changed

- The schema pin is serial 183 (`v0.34.2-dist.183`). No type and no field moved; the words of some fields' hints did, and
  with them the comments on the generated structs (an Ability's tradition, a Character's reputation, an Event's start and end in
  the world's time unit, and a few more).
- A folder export says folder format 0.3.35 (`format_version` in its `world.json`), where it said 0.3.34. That version
  writes down what a world file made for somebody else carries (above); nothing else in a folder changes.
- **`OWFields::IsOwnField` says no for `came_in`** (and `Is Own Field` on Blueprints): by which way an element came in, which
  the server tells a visitor of some open worlds. It is the server's word about the element, no field of your world, so a tool
  that lists a world's own fields no longer shows it. `OWFields::ServerFields` lists it.
- **The Open with menu offers Subs on a world**, where it offered it on a Character alone (the OnlyWorlds tools list at
  `635fa00`). Draw and Bring your world joined the list; neither opens a world by a link yet, so no menu shows them.
- **A world file leaves out `came_in` with the other author fields** (`OWWorldArchive`'s packs, `PackWorldFolder` and
  `PackToFile`): by which way an element came in speaks of the world you read and not of the copy you hand on. `world.json`
  loses its own `came_in`, two numbers, and keeps every other key. Only a file made from a visitor's read has any.
  `include_author_fields` carries them as before. `OWWorldArchive::AuthorFields` holds six names where it held five.
- `OWClient::PatchWorld` leaves a World's `came_in` out of what it sends, as it does `counts`: two numbers the server tells
  a visitor of some open worlds (`OWClient::WorldReadOnlyFields`).

## [0.35.0] - 2026-12-29

A minor release because it adds public API (below): an invite made for an AI says what the AI is called. And a world kept
deep on a Windows disk opens whole. Nothing you call is renamed.

### Added

- **A join preview says what an AI is called** (`OWJoinPreview::agent_name`, and `AgentName` on `FOWJoinPreview`): a link made for an AI can carry the name its maker gave it. Read it
  before you redeem and send it as the agent's name; it is empty when they gave none, and on every other link.

### Changed

- The schema pin is serial 178. The two new rules since 176 are for tools that show a book chapter by chapter (two
  Characters who turn out to be one person, and a name an element is given later, both on the [reveal
  page](https://github.com/OnlyWorlds/schema-dist/blob/main/profiles/reveal.md)), which this SDK has no reader for: nothing
  you call changes.

### Fixed

- **On Windows a world kept deep on disk opens whole**, also on a machine where long paths are off, which is Windows'
  default. A file whose path is 260 characters or longer did not open there, so an element was missing and a `world.json`
  that deep was no world. Such a world is now read, saved, packed and deleted from like any other.

## [0.34.0] - 2026-12-27

A minor release because it adds public API (below): a world's strand may be three things a person chose, with the links that
tie them. Nothing you call is renamed, and a strand of the older form reads as before. If you show a strand, a world may
now begin with a Character or a Location alone: its story's slot is empty while others are filled.
New beside it: a point on a Map, said in the pixels of a Map below it (`Down Of` on Blueprints).

### Added

- **`OWMapSpace::DownOf(map, from, x, y, maps)`, and `Down Of` on Blueprints: a point on a Map, in the pixels of a Map below
  it** (the map-space profile's [rule 15](https://github.com/OnlyWorlds/schema-dist/blob/main/profiles/map-space.md);
  parity with the TypeScript SDK 4.285.0's `downOf`). For a tap on a region that lands in a town, or a road drawn on the
  wide Map that a closer one shows: the other way from `CarryOf`, with the same four-part answer. Where there is no way
  down, `stop` says why and the point is brought no part of the way. The shared fixture's 28 `down_cases` are replayed.
  `CarryOf` answers as before.
- **`OWStrand::StrandOf` reads a strand of three**, and `UOWStrand`'s nodes with it ([the strand profile](https://github.com/OnlyWorlds/schema-dist/blob/main/profiles/strand.md), serial 175): a story or an
  Event, a Character and a Location, each what a person chose. The World's `x_strand` is one when it has the member
  `character`, null included. Its slots ask for no link, so a chosen Character stands there whoever the story's
  `protagonist` is, and a world may begin with any one of them. `ties` says how they belong together, an `OWStrandTie`
  (`from`, `field`, `to`) for each link from one to another, on Blueprints `Ties` with `bHasTies`, and
  `OWStrand::MembersOfThree` names the mark's members. A front door's strand carries its ties as served.
- A mark without `character` is read exactly as before and has no ties.

### Changed

- The schema pin is serial 176. The shared strand fixture holds 87 cases where it held 42 (serial 175). The room fixture
  holds two more cases on what a line hangs on, which has no reader here yet: a message whose `x_room_of` is no text, a
  list with the word `letter` in it included, is a line like any other, as `OWLens::TalksOf` already read it (serial 176).

## [0.33.0] - 2026-12-26

A minor release because it adds public API: `OWCalendar::WorldNow(world)`, and `Get World Now` on Blueprints, which say
when it is in a world. Upgrade if your game or tool opens world folders other people made: a link inside such a folder no
longer brings files from outside the world into it, or into the `.owworld` you pack from it. A world download that holds
a type this version does not know is written as a folder now, without that group. Nothing you call is renamed.

### Added

- **`OWCalendar::WorldNow(world)`, and `Get World Now` on Blueprints: when it is in a world**, or nothing where the
  world does not say (the calendar profile's "The world's now", serial 174; parity with the TypeScript SDK 4.280.0's
  `worldNow`). It reads a folder's `world.json` (`time_current`) and the API's world body (`time_range_current`). A 0
  says nothing, since it is what a world holds that nobody ever set, and the second key is read past a first one that
  says nothing.

### Fixed

- **A lens in a world whose now was never set no longer cuts what is dated after 0.** `OWLens::Resolve` and
  `OWGraph::WorldGraph`, and their Blueprint nodes, took the default 0 for a date, and an Event of the year 1205 was
  left out as lying in the future. A reading that asks for 0 still gets 0.
- **A world folder is read, packed, written and deleted from through no link inside it.** A symbolic link, and on Windows
  a junction, was followed wherever it stood, so text from outside the world came into the game and into the `.owworld`
  made from the folder, and `OWWorld::DeleteElement` could delete a file outside the world. Now, as in the TypeScript SDK
  4.276.0 and the Python package 0.188.0:
  - `OWWorld::ReadFolder` passes over a link and names it in `errors`, one line each: `elements/location: a link: not
    followed, so what it leads to was not read`. A `world.json` that is a link is no `world.json`: the folder is refused,
    and `OWWorld::FolderFault` and `Open World Folder`'s error say it is a link.
  - `OWWorldArchive::Pack` and `PackFolder`, and `Pack World Folder` on Blueprints, refuse a folder with a link where a
    file or folder it carries would be; the message gives the cause, `link`, and the path, and nothing is written.
  - `OWWorld::WriteFolder` refuses to write through a link, before it writes anything, and `DeleteElement` looks in none.

  **If you keep links in a world on purpose** (a shared `media/`, say), put the files themselves there: what a link leads
  to is no longer read. The folder you pass may itself be a link, or lie under one. A file OneDrive keeps, a compressed
  file and a hard link are no links and read as before. New for a tool that walks a world itself: `OWFiles::IsLink` and
  `OWFiles::Look`, and `CollectContent` and `CollectRecords` can hand back the links they met.
- **A world download with no `elements`, or with something other than an object there, is refused** (`not_an_export`), by
  `OWWorldExport::Read` and `ReadFile` and by `Open World Export` on Blueprints. It opened as a world with no elements,
  so another tool's file, or one edited by hand, looked like an empty world. A world that has none still opens: onlyworlds.com
  writes `"elements": {}` for it. `OWFolderExport::ExportFile` refused the second of the two already, and wrote an empty
  world folder for the first.

### Changed

- **`OWFolderExport::ExportFile` writes a download that holds a type this version does not know, without that group,
  where it refused the whole file.** The day the standard gains a type, an older version of this package would have kept
  a person out of their whole world for one new kind. The new `OWFolderExportReport::left_out` gives each group
  left out by its key, with how many bodies it held (0 when it was no list): check it before you tell a player the folder
  is their whole world. The reader, `OWWorldExport::Read`, left out the same groups already and named them in a line of
  text; its result now has the same `left_out`.
  Only a key that is none of the 22 types is left out so, and none of its bodies is written, also one that declares a
  type of the 22. Every other refusal stands.
- A message marked `letter`, one member's message to another sent outside any room, is in no talk: `OWLens::TalksOf`
  answers an empty list for it, where it named the Objects and Constructs the message links. On Blueprints, `Talks Of`
  answers the same. A game that shows the talk on an element by this call no longer shows those messages there. The
  word counts only as written: `Letter`, or the word with a space round it, is still a line. Such a message is still a
  room element, and is unread for its recipient like any other.
- The schema pin is serial 174. The shared calendar fixture gains 16 cases of a world's now and the shared lens fixture
  three; the room fixture gained the cases for the word `letter` (serial 173), and the message fixture one (serial 172).
  The new profile on ties to a Location, who lives there, who holds it and who works there, has no reader here yet.

## [0.32.0] - 2026-12-23

A minor release because it adds public API: `OWApiError::IsIdDeleted`, and `EOWApiErrorCase::IdDeleted` on Blueprints.
When a game sends an element this world deleted and the server refuses it, the game can now tell that from an id that
is merely taken. The README also says what a key shipped in a game shows its players, and how to ship without one.
Upgrade from 0.31.3; nothing you call is renamed.

### Added

- `OWApiError::IsIdDeleted` (409 `id_deleted`, new on the server): a create under the id of an element this world deleted,
  by someone who may not put it back. The world's owner, a co-builder and whoever deleted it can; from anyone else nothing
  is written. Leave that element out and go on, and never send it under a new id, which makes a copy of what was deleted.
  In a bulk write it is that item's slot. On Blueprints it is `EOWApiErrorCase::IdDeleted`, through `Is Api Error`. Parity
  with the TypeScript SDK 4.274.0, its test vector ported.

### Changed

- The list of OnlyWorlds tools at `defd462`, as the TypeScript and Python SDKs carry it. No row a game reads differs.
- The schema pin is serial 171. The shared record fixture gains a case, a marked Event that names no Character and so is
  on nobody's list, which this package already answered. The comment on a record's `version` says what the record page
  now says: with `seed` it fixes the engine's dice, not what a setup or a person chose.
- The README called a read key (`ow_r_`) the one to ship in a game. One the world's owner made also reads the elements
  they hid, so a game that ships it hands those to its players. It now says so, and names the two ways that keep it in:
  a public world read with no key, by its id, and a file packed without what is hidden.

## [0.31.3] - 2026-12-22

A patch release. The list of OnlyWorlds tools this package carries is current again: a visitor looking at a
public world's Character is offered Subs, the convoy game, with no account. Upgrade from 0.31.2; nothing you call is renamed.

### Changed

- **The tools list** at `602fc32` (the OnlyWorlds tools list): Subs now opens a public world's Character with nothing
  signed in, so the openers offer it to a visitor as a plain row, no longer as one that needs an account.
- The README says how a world on disk travels in a packaged game: from a folder under `Content` that the project's
  "Additional Non-Asset Directories To Copy" names.

## [0.31.2] - 2026-12-21

A patch release. Institution is now drawn in pink and Trait in blue, the standard's new drawing defaults (serial
170), and a layout keeps its shape when a type's colour changes. Upgrade from 0.31.1; nothing you call is renamed.

### Changed

- **Institution is drawn in pink and Trait in blue** (the standard's drawing defaults, serial 170): `OWPresentation::GroupOf` and Blueprints' `UOWPresentation`
  answer them so. The four colours themselves stay, and a picture already laid out keeps its shape. A game that
  drew either type by its default colour shows the new one.

### Fixed

- **`LayoutByKind` and `LayoutAround` no longer follow the colours a type is drawn in.** The kinds
  stand in the order the layout page gives them, read from the shared fixture's `groups` and `group_order`; until now
  the order came from the presentation file's colour groups, which held the same words. When a type's colour changes,
  its picture keeps its shape. No point moves with this release.
- The schema pin is serial 170, and the client's reference says onlyworlds.com stores a value at most 16 levels
  deep (it was 200); a deeper one is sent and answered by the server's 422, which names the key.

## [0.31.1] - 2026-12-20

A patch release. A visitor's menu of tools now offers Tactical Tangle as a plain row on a public world, since Tangle
opens one with nothing signed in; and the schema pin moves to serial 169, the folder format to 0.3.34. Upgrade from
0.31.0; nothing you call is renamed.

### Changed

- **Schema pin to serial 169** (`v0.34.1-dist.169`), and the folder format to 0.3.34: an exported `world.json` now says
  `"format_version": "0.3.34"`. The folder format now says a writer never emits `__MACOSX`, `.DS_Store` or
  `Thumbs.db` at any depth, `records/` and `media/` included, which this plugin already did since 0.31.0. The world
  file test set's three new OW-4 cases run here: a reader holds none of the four such names inside `records/` and
  `media/`, and the source they come from packs as its two writer cases say (the four left out, every other file byte
  for byte). The rest of the serial is nothing this plugin reads; the generated models changed in their serial stamp
  only.

- **The tools list** at `417b8be` (the OnlyWorlds tools list): Tactical Tangle now opens a public world with nothing
  signed in, so `OWOpeners::OpenersFor` and its Blueprint node offer it to a visitor as a plain row, no
  longer as one that needs an account.

## [0.31.0] - 2026-12-20

A minor release because it adds public API: `OWWorldArchive::IsJunk` is exported. A world file and a folder write no
longer carry the files an operating system leaves in a folder (`__MACOSX`, `.DS_Store`, `Thumbs.db`), and a folder read
ignores them, as the folder format now rules; a step's two facts about a day outside the months can both be read from
the editor's Python; and the schema pin moves to serial 168. Upgrade from 0.30.3; nothing you call is renamed.

### Changed

- **Schema pin to serial 168** (`v0.34.1-dist.168`), and the folder format to 0.3.33: an exported `world.json` now says
  `"format_version": "0.3.33"`, its one changed byte. The standard now says any text field may hold Markdown, which a
  reader shows as it is or draws (never raw HTML, never a fetched image); this plugin hands a text over as it is, so a
  game that draws one runs the standard's 26 cases (`fixtures/folder-reader/markdown-in-text.cases.json`). A calendar
  may carry an `x_identity_key`, so two worlds' dates can be told comparable (`profiles/identity.md`, 29 cases);
  nothing here compares two worlds' dates. A saved `by-links-3d` Map may say where the method's 0 lies
  (`x_layout.settings.origin`, three whole numbers), so a tool can hand its Pins back as `held`, each less `origin`, at
  a held unit of 1; nothing here saves or reads back such a Map. The method's fixture holds one case more, 117, which
  the layout already answered as written. The generated models changed in their serial stamp only.
- **`UOWCharter`'s documentation passes on one more sentence of the charter profile**: a world's house rules may narrow what an AI does
  in the world, never rule its connection to it (the credentials it holds, where it keeps them, and the address, world
  and headers its calls carry). A game that hands a Charter to an AI tells it so. No answer moves.

### Fixed

- **A step's two facts about a day outside the months can both be read from the editor's Python.** `FOWStepBreakdown`'s
  `bIntercalary` and `Intercalary` were one name there, `intercalary`: the editor warned at every start, and a script
  got the flag and never the day's name. Now `is_intercalary` is the flag and `intercalary` the name ("Yearsgate", or
  empty on an ordinary day, so `if step.intercalary:` still reads as before). C++ and Blueprints are unchanged. A test
  walks every struct, class and node of the plugin for two names that would be one in Python; this was the only pair.
- **A world file and a folder write leave out `__MACOSX`, `.DS_Store` and `Thumbs.db`** at any depth, `records/` and
  `media/` included, as the folder format's OW-4 now rules: the operating system writes them, never a producer. Packing
  a folder no longer carries them (`Thumbs.db` and anything under `records/` went in before), `PackFiles` and
  `PackWorld` leave out any they are handed, and `ToFiles`, so `WriteFolder` and `OWWorld::Pack`, leaves out any among
  `other_files`. The folder read now ignores them too: `ReadFolder` kept them in `other_files` (and named an
  `elements/__MACOSX/` folder in `errors`), so a write to a new folder copied them. The archive read already ignored
  them; any other name, `thumbs.db` included, keeps what it had. `OWWorldArchive::IsJunk` answers whether a path holds
  one.

## [0.30.3] - 2026-12-16

A patch release. The image and file tickets send the client's name, as the element writes do, and Windrose's
links in the tools list carry `{from}`. Upgrade from 0.30.2; nothing you call is renamed.

### Changed

- **The image and file tickets name the client.** `CreateMediaTicket` (so `UploadImage` too) and `CreateFileTicket`
  (so `UploadFile` too) now send `X-OW-Client` with the client's name (`OWClientConfig::client`, or `unreal-sdk` when
  none is given), as the element writes do; on Blueprints, the upload nodes send the config's `Client` the same way.
  The server's API document declares the header on `POST /media/ticket` and the 22 `POST /{type}/{id}/files` routes,
  and the server names the tool in its record of a ticket refused at a world's daily count. The file ticket still
  sends `X-OW-Agent` on a client declared an agent; the image ticket still sends none. Nothing the server answers
  changes. Parity with the TypeScript SDK 4.256.7, its test vector ported.
- **`OWTools` repinned at the tools list's `c49b245`: Windrose's links carry `{from}`.** Its world and element links
  now end in `&from={from}`, which `OWOpeners::OpenersFor` and the Open with nodes fill with the surface's own tool as
  they fill every other row's (and remove when the surface names none), so Windrose can tell a press from
  onlyworlds.com. Still eight rows (tools.json sha256 `8a9d4be3…`), the same pin as the TypeScript SDK 4.258.1.
- Tests only: the wire fixture re-vendored from the Unity SDK (the server's API document `a56c47f90a30`), which
  declares `X-OW-Client` on the image and file ticket routes; no route, body key or error code moved.

## [0.30.2] - 2026-12-15

A patch release. Validation gives an era whose direction is anything but `"down"` the up check, as the reading
already counts it, so an era running up with its end before its start is reported. `OWApiError::Limit` documents
the three world totals onlyworlds.com now refuses a write past. Upgrade from 0.30.1; nothing you call is renamed.

### Changed

- **`OWApiError::Limit` names a world's three totals**: keel now refuses a write that would take a world past 50,000
  elements, 16 MB of text or 250,000 links with a 422 whose `limit` is `world_elements`, `world_bytes` or
  `world_links` (the numbers are in the API document's `info.x-ow-limits`). The reading was already an open string;
  its documentation names the three, and a test reads each with no element predicate claiming it.

### Fixed

- **Validation gives an era whose direction is anything but `"down"` the up check**: its end must come after its
  start, as the reading already counts it up. Parity with the TypeScript SDK 4.256.4.

## [0.30.1] - 2026-12-15

A patch release for the calendar. An era whose `abbrev` is not a string prints the era's name, as the standard now
says, and a calendar holding such an abbrev is no longer refused for its length. Validation, and the Blueprint node
`ValidateCalendar`, no longer report an open era as overlapping a later era whose direction is anything but `"down"`.
Calendar arithmetic near the ends of a 64-bit int is exact or refused, never a wrapped number, and no longer relies on
signed overflow: a year near the top reads exactly, and a typed date past the range is refused instead of landing in
the wrong era. The schema pin moves to serial 165, whose calendar cases this plugin already read as written. Upgrade
from 0.30.0; nothing you call is renamed.

### Changed

- **Schema pin to serial 165** (`v0.34.1-dist.165`). The calendar profile now says that `{era}` prints an era's
  `abbrev`, or its `name` when the `abbrev` is absent, and that an optional key of the wrong kind reads as absent: an
  era's `direction` is down only when it is the string `"down"` and its `restart` off only when it is `false`, and an
  `abbrev` or a `step_name` that is not a string is ignored and counts toward no size bound. Its steps 4 and 5 now say
  what every reader here already did: an `up` era holds the steps from its `start` up to its `end`, which is not in it,
  and a `down` era the steps below its pivot down to its `end`, which is; an `up` era without `end` runs to the next
  `up` era in order of `start`; and a line closes up around an empty token in three passes. Its fixture holds 30 new
  cases, 221 in all, which `OWCalendar` reads as written with the abbrev and the open era's end below. No schema file
  moved and the folder format stays 0.3.32. Nothing else changes in a reader; the generated files changed in their
  serial stamp only.

### Fixed

- **An era's `abbrev` that is not a string is ignored.** The era token (`{era}` in `OWCalendar::FormatStep`),
  `FormatYearLabel`, `FormatMidLabel` and `EraLabel` print the era's name where they printed the value as JavaScript's
  `String()` would (`12`, `true`, `[object Object]`, a list's items joined), and `OWCalendarEra::abbrev` is absent for
  it. An abbrev of `0` or `false` no longer leaves the year label bare: it prints the name too. A calendar whose era
  holds a long list as its abbrev (300 one-letter strings) is no longer refused: nothing of such an abbrev counts toward
  a size bound. Date entry already read past it. A string abbrev, the empty string included, prints as before. Parity
  with the TypeScript SDK 4.256.2, its test vector ported.
- **Validation ends an open era at the next era that is not down.** `OWCalendar::ValidateValue`, and the Blueprint
  node `ValidateCalendar` that calls it, no longer report an era with no `end` as overlapping a later era whose
  `direction` is anything but the string `"down"` (`"sideways"`, `"DOWN"`, a number, an object): such an era counts up
  and ends the open era where it starts, as the reading already had it. A down era is still passed over. Parity with
  serial 164's calendar fixture.
- **Calendar integers are exact or absent near the ends of a 64-bit int, never wrapped.** Before, a year whose first
  step lies past int64 wrapped to a step of the other sign (year 1372 of a year of 2^53 - 1 steps opened at a negative
  step), and so did the month starts and parsed dates in it; a step near either end of the range read a wrong year
  (`OWCalendar::AbsoluteYear` answered 11024 for the top step where the year is 1024, so `DisplayYear` and a
  `ParseDate` with such a `now` were wrong too); a leap rule with an `offset` gave a wrong `YearLength` and
  `IntercalaryInYear` for years near ±2^63; and a year read through an era could flip sign, so `ParseDate` read a date
  below the range as one inside the era named. The C++ behind these was signed overflow, which C++ leaves undefined; no
  year path overflows now. Every answer that fits an int64 is exact, and one that does not has none: `MonthStartSteps`
  (and its Blueprint node) answers an empty list for such a year, `ParseDate` the error `unrecognized: "<the input>"`
  (the kind a number past int64 already gets; the Blueprint node answers false with that Error), and `YearStartStep`,
  `AbsYearForEraYear` (its Blueprint node too) and `DisplayYear` answer the int64 minimum, -9223372036854775808. On a
  year of 2^53 - 1 steps that is year 1025 and -1025 on; on a year of 365 days, years past about ±2.5 × 10^16. The
  TypeScript SDK answers rounded numbers there. Unchanged: the Blueprint nodes `YearStartStep` and `YearLength` still
  answer false for a year that opens past ±(2^53 - 1), and `WeekdayForStep` gives no weekday past the exact range.

## [0.30.0] - 2026-12-14

A minor release. An Open with link can tell the tool it opens which menu the reader pressed (`{from}`); an element
write leaves the platform's marks out, so a body read and sent back is no longer refused for one; a tools row the
plugin cannot read is left out and named, and the rest of the menu still answers; the server's refusal of a marked
write has its own check, in C++ and on Blueprints. The plugin follows two steps of the standard, serials 162 and 163,
neither of which moves a reader.

### Added

- **`{from}` in an Open with link template: a tool learns which menu a reader pressed.** A tools row's `open.world`
  or `open.element` may hold `{from}` as the whole value of one query parameter (`?NAME={from}` or `&NAME={from}`,
  then `&`, `#` or the end, at most once). `OWOpeners::OpenersFor`, and the Open with nodes through it, fill it with
  the surface's `tool` (`Tool` on the Blueprint surface), percent-encoded (`A-Z a-z 0-9 - . _ ~` kept, every other
  UTF-8 byte as `%XX`), before `{world}`, `{type}` and `{id}`; when the tool is absent or empty, the parameter is
  dropped with its separator, and a `?` left dangling or an `&` left first is mended (`X?from={from}&a=1` opens
  `X?a=1`). Any other use of `{from}` refuses the row, its message naming it. Parity with the TypeScript SDK 4.253.0:
  the shared Open with fixture holds 15 new cases, the same bytes as the TypeScript and Python packages' copies.
- **`OWApiError::IsServedTrimmedNotWritable()`**: keel refuses a write that carries its `x_served_trimmed` mark with a
  422 `served_trimmed_not_writable`, naming the key, and nothing is written. The typed element writes leave the mark
  out, so a hand-made `OWClient::Request` is where this is met: drop the mark and send again. Parity with the
  TypeScript SDK's `isServedTrimmedNotWritable` and the Unity SDK's `IsServedTrimmedNotWritable`. On the Blueprint
  surface, `EOWApiErrorCase::ServedTrimmedNotWritable` through `Is Api Error`.

### Changed

- **`OWOpeners::OpenersFor` and `OpenersForJson` leave out a tools row they cannot read, and answer the rest of the
  menu.** A row that is not an object, has no string `id` or `name`, or carries an `open` value outside the tools
  list's format (a link template that is refused, a `needs`, `element_skips`, `element_types`, `opens_public` or
  `worlds` it does not allow) no longer makes the whole call a mistake with no rows: that row is left out, and the
  menu is answered as if it were not in the list. A row left out is never silent: the new
  `OWOpenersOptions::on_skip` (and a new last argument of `OpenersForJson`), an `OWOpenerSkipHandler`, is called once
  for each, in the list's order, with an `OWOpenerSkip` (`id`, `index`, `reason`: the row's id when it has a string
  one, its place in the list, and what is wrong with it); with none, the call writes one line on the standard error
  stream naming every row left out. The Blueprint nodes `UOWOpeners::OpenersFor` and `OpenersForAddress` read the
  baked list, which leaves out no row; were one left out, they say it once per call as a warning on
  `LogOnlyWorlds`. A caller's own mistakes (the address, the kind, the surface, the options, a `tools` that is not an
  array) are still refused. Parity with the TypeScript SDK 4.256.0, its test vector ported.
- **`OWTools` repinned at the tools list's `626e166`: Windrose opens on its two worlds.** Its row now opens a world
  (`?world={world}`) and an element (`&element={id}`), needs nothing, skips rooms, hidden and proposed elements, and
  lists the two worlds it carries in `open.worlds`, so `OWOpeners::OpenersFor` and the Open with nodes offer it only
  on Sikelia and Moppetopia and on their elements, a live row after Subs; its client name is `windrose`. Still eight
  rows (tools.json sha256 `eb1b0ce5…`), the same pin as the TypeScript SDK 4.253.0. A menu on Sikelia or Moppetopia
  now has one row more.
- **An element write leaves the platform's marks out.** The marks are `hidden`, `known_of` and `x_served_trimmed`
  (schema-dist's `server_fields.json`, list `marks`): each is the platform's word about a copy it served, never a value
  a person wrote, so `Create`, `Upsert`, `Patch`, `Bulk` and `Propose` (and the write nodes on them) no longer send
  `x_served_trimmed`, as they already left out `known_of`; `OWClient::ReadOnlyFields` now lists both, and an `OWEdit`
  never sends them. A mark is not an extension whatever its prefix: every other `x_*` key still goes as given.
  `hidden` goes only on a create (`Create`, `Upsert`, `Bulk`; `OWClient::Sanitize` takes a `create` flag, false by
  default), where `hidden: true` makes the element hidden; `Patch` and `Propose` now leave it out, since an update
  ignores it. Nothing is lost: the fields a mark names (`characters`, `narrator`) stay in the body, so a trimmed list
  sent back keeps what the writer cannot see, and `left_out_seal` goes back as served. A whole body read and sent back
  no longer meets the server's 422 naming `x_served_trimmed`; a hand-made `Request` still sends what it is given.
  Parity with the TypeScript SDK 4.255.0, its test vector ported.
- **Schema pin to serial 163** (`v0.34.1-dist.163`; serial 162 before it). Serial 162 moves the README's and the
  message page's wording and the Markdown profile, which this plugin does not read. Serial 163: the message profile's
  fixture holds eight room-mark cases, 131 in all: a message carrying the room mark (`x_room_of`) is read as any other,
  which `OWMessage` already did. No schema file moved and the folder format stays 0.3.32. Nothing changes in a reader;
  the generated files changed in their serial stamp only.

## [0.29.1] - 2026-12-14

A patch release: the plugin follows two steps of the standard, serials 160 and 161, and folder exports stamp format
0.3.32. Nothing a game calls changes. The standard now rules that a multi-link's order is part of its value; the
edit session already compared lists place by place, and a test now holds it to the standard's cases.

### Changed

- **Schema pin to serial 161** (`v0.34.1-dist.161`) and folder exports stamp `format_version` 0.3.32. The standard
  now rules that a multi-link's order is part of its value: the same ids in another order are another value, and a
  tool that decides whether a list has changed compares it place by place. `OWEdit` already did, so a reorder alone
  is sent; a test now holds it to the standard's cases. The address profile gains eight cases (`ow://Event` refuses
  as `bad_world`; a read at or past the end of a text finds nothing), which `OWAddress` already answered. Nothing
  changes in a reader; the generated files changed in their serial stamp only.

- **Schema pin to serial 160** (`v0.34.1-dist.160`). One phrase in the presentation file `phrases.json` changes: read
  from the Character, the protagonist link now says "protagonist of". This plugin does not read that file. No schema
  file moved; the generated files changed in their serial stamp only.

## [0.29.0] - 2026-12-13

A minor release because it adds public API. Every reader of the C++ core that a game calls now has a Blueprint node:
the core's public calls were listed one by one against the nodes, and the missing ones were built. Among them are the
report profile's readers, a calendar's exact years, a new element id, a link field resolved against a held world, a
strand as a server serves it, and starting a held world over (`UOWWorldCache::ClearCache`, refused while a sync is in
flight). An API error's thirty cases are now one pure node over an enum (`UOWApiErrors::IsApiError`). Each new node
answers what the core answers on the same input.

### Added

- **More of the core's readers reach Blueprints**, found by listing every public call in the C++ core against the
  Blueprint nodes. The report profile on its own elements and lines: `UOWReports::IsReport`, `IsBoardEntry`,
  `ReportTalksOf` (the Objects and Constructs a report is shown with), and `ReadReportLine` and `ReadReportLines` (a
  report's consequences line by line: what a reader shows and the element each line names, with where the address
  sits in the line, counted in the string's own characters). The room's talks: `UOWLens::TalksOf` and
  `TalkElementsOf`. An opened folder world takes a new element (`UOWWorld::AddElement`, the body as JSON text with its
  own id) and a world.json key (`SetWorldInfo`). The profiles' comparison and order, for sorting names as every reader
  does: `UOWText::TrimAndFold` and `CompareByCodePoint`. A calendar's exact years and a person's pick:
  `UOWCalendars::YearStartStep`, `YearLength`, `ResolveCalendar` and `ResolveCalendarNeverChosen`. A new element id,
  for elements made in a graph that link to each other before they are written: `UOWLibrary::NewId`. Small readers
  the other SDKs have: `UOWAddresses::IsUuid`, `UOWLibrary::KeyKindOf` (with `EOWKeyKind`), `IsKnownOfJson`,
  `FileKindOf` and `FileExtensions` (for a file picker), `UOWLens::IsOwnField`, `UOWOpeners::MarksOf` and
  `UOWPresentation::Types` (the 22 type slugs). Each answers what the core answers on the same input.
- **Every reader of the core a game calls now has a Blueprint node.** The last five: a proposal row read from its JSON
  text (`UOWApiErrors::ProposalFromJson`, for `FOWApiError.Proposal` when a write became a proposal, or a bulk item's),
  a strand as served read into its slots (`UOWStrand::ServedStrand`, for `FOWReadingAids.StrandJson`), the held
  elements a list of ids or a link field names (`UOWWorldCache::ResolveIds` and `ResolveLink`, the ones not held
  skipped), and letting go of a held world (`UOWWorldCache::ClearCache`: every element and where the last sync
  stopped, so the next `SyncWorld` walks the whole world again; refused while a sync is in flight, like
  `UpsertElement` and `RemoveElement`; `GetHeldWorld` shows it empty at once).
- **An API error's cases on Blueprints: `UOWApiErrors::IsApiError(Error, Case)`.** One pure node over the new enum
  `EOWApiErrorCase`, the thirty cases the core reads from an error (`NotFound`, `PreconditionFailed`, `PinRequired`,
  `QuotaExceeded`, `ElementTooLarge`, ...), each read from the error's status, code, param and body as the core's
  predicate of the same name reads it, so a graph branches on a case instead of comparing code strings.

### Changed

- `UOWSignInLibrary::NeedsSignIn`, `IsSignInExpired` and `UOWWorld::GetElementIds` now call the core's own readers
  (`OWApiError::NeedsSignIn`, `OWSignInResult::IsExpired`, `OWWorld::OfType`) instead of a copy of their rule; their
  answers are unchanged, and they follow the core from now on.

## [0.28.0] - 2026-12-13

A minor release because it adds public API. A C++ owner and a Blueprint maker can now stop a call in flight (a long
upload, a folder export, a sync), from a Cancel button or when a level ends, and then let go of the client safely: in
C++, `OWClient::Stop()` answers every call in flight once, with the new error kind `Stopped`, before it returns, so the
client and its cache may be destroyed after it (or used again); on Blueprints, every async node has a `Stop` that fires
`OnFailure` once, kind `Stopped`, and lets the node go. A request already sent may still land. More of what the C++
core already held now reaches Blueprints too: a held world takes in an element read over the API, or lets one go
(`UOWWorldCache::UpsertElement`, `RemoveElement`), and there are nodes for a world's strand (`UOWStrand`), its report
threads (`UOWReports`), the charter's design parts and a Domain's sentence (`UOWCharter`), and a lens recipe's keys
and a type's fields (`UOWLens`).

### Added

- **A C++ owner can end its client's calls before it goes: `OWClient::Stop()`.** Until now an `OWSync` walk or an
  `OWFolderExport` held the client and the cache by reference until its last answer, so an actor that kept both as
  members and destroyed them in `EndPlay` while one was in flight left the next answer reading freed memory. Now
  `EndPlay` calls `Client->Stop()` first. Every call of that client in flight answers once, before `Stop` returns, with
  the new error kind `OWApiError::Kind::Stopped`, and ends as it ends on any failure: a sync puts its cache back as it
  was and is no longer `Syncing`, an export writes nothing, an upload stopped at its ticket never sends its bytes, a
  `ListAll` sends no next page. Once `Stop` returns, nothing touches the client or the cache again and a late answer
  from the transport is dropped, so both can be destroyed. A request already sent is not called back, so a write in
  it may still land. The client stays usable: a call made after `Stop` returns is sent as usual. A Blueprint graph
  needs none of this (its nodes keep themselves and their cache alive until they answer); the Blueprint error kind
  gains `Stopped` to match the core's, which a node's own `Stop` answers (below).
- **A Blueprint graph can cancel a call: `Stop` on the async nodes.** Wire a node's Async Task pin to a Cancel button,
  or call `Stop` when a level leaves mid-sync. Every client node (the reads, the writes, the file nodes, the folder
  export, the join and account nodes) has a `Stop` that fires `OnFailure` once, at once, with `Error.Kind` `Stopped`,
  and lets the node go; the late answer changes nothing. Each node has a client of its own, so `Stop` ends that node's
  call alone. A write or an upload already sent may still have landed, and `RedeemJoin`'s code may be spent: the
  error's words say so. `SyncWorld`, `BaselineWorld` and `HasWorldChanges` have a `Stop` too: the cache is left as it
  was and is no longer syncing. A cache's syncs share one client (so its tip tag lives between polls), so stopping one
  stops a `HasWorldChanges` in flight on the same cache as well. Nothing happens before the node is activated or after
  it answered. The sign-in node's `Stop` is unchanged; it is now this same function.
- **The last of the core's readers reach Blueprints.** `UOWWorldCache::UpsertElement` and `RemoveElement` put an element
  read over the API (a `ReadElement`'s `Json`, a write's answer) into a held world, or take one out, and the held world
  shows it at once; both are refused while a sync is in flight. `UOWStrand::StrandOf` reads a world's strand (its story,
  happening, place then, hero and place now) as one lens reader sees it, from the mark in world.json. `UOWReports`
  groups reports into threads by their `parent_narrative` (`ReportThreadsOf` over an opened world,
  `ReportThreadsOfJson` over an API list). `UOWCharter::DesignPartsOf` lists the Objects and Constructs in design or
  locked, and `UOWCharter::FirstLine` gives a Domain's sentence. `UOWLens::CheckKeys` says whether a lens's recipe is
  legal and which key is not, `UOWLens::FieldsOf` lists a type's fields with what each holds and where a link points,
  and `UOWLens::PublicFieldsOf` the fields a known-of stub keeps. Each answers as the core does on the same input, held
  to the profiles' conformance fixtures.

## [0.27.0] - 2026-12-13

A minor release because it adds public API: four readers the C++ core already held now have their Blueprint nodes,
so a Blueprint maker can open a game on a world's best first view (`UOWLanding::LandingOf`: its most-linked Characters
with what each reaches, the world's gaps, and whether to draw the gaps or the graph first) and show its most linked
elements of each type (`MostLinkedOf`), both over the graph one reader may see; link the names a line of dialogue, a
quest log or a tooltip mentions to the elements they belong to (`UOWNameFinder`, its offsets in the `FString`'s own
characters, so `Mid` cuts each name as written); read the game runs a Character took part in, as the world records
them (`UOWRecords`); and draw a type's colour group and icon (`UOWPresentation`). The C++ core is unchanged.

### Added

- **A world's first picture on Blueprints: `UOWLanding::LandingOf` and `MostLinkedOf`.** Both take the graph
  `UOWGraph::Read` answers for a reader, so they show exactly what that reader may see. `LandingOf` answers an
  `FOWWorldLanding`: the most-linked Characters as heads, each with what it reaches (`Clusters`), what no head reaches
  (`Unclustered`), the world's gaps (orphans, near orphans, a Character with no place, a Location nobody is in), and
  `Mode`, which says whether a door draws the gaps or the graph first. Its options (`FOWLandingOptions`: how many heads,
  how far a head reaches, the size at which the mode turns) may be left unwired for the defaults. `MostLinkedOf`
  answers a few of the most linked elements of each type (`FOWMostLinked`). A known-of stub is never picked by either.
  Each answers as the core's `OWLanding` does, held to the shared landing and most-linked cases.
- **Names found in prose on Blueprints: `UOWNameFinder`.** Make one with `MakeNameFinder` from an opened world's
  elements (of the types you ask, by the fields you name: `name` alone by default, or with an alias field), or with
  `MakeNameFinderFromJson` from a list read over the API, then call `Find` on each line of dialogue, quest log or
  tooltip: every whole name in the text, the element it belongs to, and where it starts and ends. `Start` and `End`
  count the `FString`'s characters, so `Mid(Start, End - Start)` is the name as written, also after an accented letter
  or an emoji. A name two elements share is never answered, and `GetShared` lists it. `NameCase` has no default: a pin
  left at `None` is refused, so a finder never compares by the rule you did not choose.
- **A Character's game runs on Blueprints: `UOWRecords`.** `RecordsOf(World, CharacterId)` answers the runs of a game
  the Character took part in, kept in the world as Events carrying the record profile's `x_record` mark, newest first,
  each with the Character's seat and their own stories of it (`FOWCharacterRecord`); `RecordsOfJson` reads a list of
  elements read over the API; `RecordMarkOf` reads the mark on one Event (`FOWRecordMark`).
- **A type's colour group and icon on Blueprints: `UOWPresentation`.** `GroupOf(Type)` and `IconOf(Type)`, the
  presentation sidecar's defaults, outside a graph's nodes too; `GroupOrder` lists the four group words, for a game to
  give each a colour of its own.

## [0.26.0] - 2026-12-12

A minor release because it adds public API: what 0.25.0 added to the C++ core alone now has its Blueprint nodes. A
world's own settings (`PatchWorld`, beside the write nodes, answering the world as `ReadWorld` does); a new world on an
account (`CreateAccountWorld`, its options in `FOWCreateAccountWorldOptions`, answering an `FOWAccountWorldCreated`
with the new world's row and its write key, shown once), with a token that reaches the whole account: the token from
`SignInWithOnlyWorlds` reads worlds only, and the server refuses it there; an element taken out of a world held in
memory (`UOWWorld::RemoveElement`) and out of a world folder on disk (`UOWLibrary::DeleteElementFromFolder`); and
`FOWAccountWorldKey.bEnded`, a key whose sign-in token has ended, on the account worlds list's rows too.

### Added

- **A world's own settings on Blueprints: `PatchWorld(Config, PartialJson)`.** An async node beside the write nodes
  that sends `PATCH /world/` with only the keys `PartialJson` holds, so a graph can move the world's current time
  (`time_range_current`) or keep its own `x_` settings on the world. It answers the world as the server holds it
  after, as JSON text, the form `ReadWorld` answers in, so a `ReadWorld` body can be edited and handed back whole: the
  keys the server keeps for itself are left out. It goes with the key and its PIN; an account token, no key, and text
  that is not a JSON object are refused before anything is sent. Who may change which setting stays the server's rule
  (a 403 `owner_only` beyond it). The core's `OWClient::PatchWorld`.
- **A new world on an account on Blueprints: `CreateAccountWorld(Config, Name, Options)`.** An async node that sends
  `POST /account/worlds` and answers an `FOWAccountWorldCreated`: the new world's row, as `ListAccountWorlds` gives
  one, and its full write key, in `Key`, shown this once. `FOWCreateAccountWorldOptions` holds the account PIN (which
  an account with none must send with its first world), the key's name, and the folder format's provenance lines as
  JSON text, each `""` for not sent. The config's `ApiKey` must be a token that reaches the whole account, one the
  person made on their account page: the token from `SignInWithOnlyWorlds` reads worlds only, and the server refuses
  it here. The core's `OWClient::CreateAccountWorld`.
- **An element taken out of a world on Blueprints.** `UOWWorld::RemoveElement(Id)` takes it out of a world held in
  memory, so no read serves it and `WriteFolder` and `PackToFile` write it no more. `UOWLibrary::DeleteElementFromFolder(Folder, Id, Error)`
  removes its file from a world folder on disk, in whichever type folder holds it, searching only what
  `OpenWorldFolder` reads, and refusing a folder whose `elements/`, `spatial/` or `world.json` is spelled in another
  case. A world opened from a folder takes both, with `GetRoot` as the folder. The core's `OWWorld::Remove` and
  `OWWorld::DeleteElement`.
- `FOWAccountWorldKey.bEnded`: a key that is not kept and whose sign-in token has ended, on `ListAccountWorlds`' rows
  and the new world's.

## [0.25.0] - 2026-12-12

A minor release because it adds public API, and it is the release for Blueprint makers: what 0.24.0 added for C++
alone now has its Blueprint nodes. An edit session that sends only the fields a graph changed (`UOWEdit`, started by
`BeginEdit` and saved by the `CommitEdit` node); the calendar's second half as ten pure nodes on `UOWCalendars` (a
typed date read back to a step with `ParseDate`, `AbsYearForEraYear`, a span in words with `FormatDuration` and
`ApproxYearLength`, `MonthStartSteps`, `EraDomains`, a timeline's labels with `FormatYearLabel` and `FormatMidLabel`,
the calendar a world speaks with `GetSpeakingCalendar`, and a calendar checked with `ValidateCalendar`); what one
Character knows in one read (`ReadDraught`); and any route of the API on the config's own rules (`SendRequest`). The C++
core adds a world's own settings (`OWClient::PatchWorld`), a new world on an account
(`OWClient::CreateAccountWorld`, with a token that reaches the whole account: a game's own sign-in reads worlds only,
and the server refuses it there), an element taken out of a world in memory and out of a world folder on disk
(`OWWorld::Remove`, `OWWorld::DeleteElement`), and `OWAccountWorldKey::ended`.

### Added

- **A world's own settings, from C++.** `OWClient::PatchWorld(partial, done)` sends `PATCH /world/` with only the keys
  given and answers the world as the server holds it after, so a game can move the world's current time
  (`time_range_current`) or keep its own `x_` settings on the world. A `GetWorld` body can be handed back whole: the
  keys the server keeps for itself (`OWClient::WorldReadOnlyFields`, beside `ReadOnlyFields`) are left out, and
  everything else is sent as given, null included. It goes with the key and its PIN, never `X-OW-Agent` or
  `X-OW-Client`; an account token, a keyless client and a body that is no JSON object are refused before anything is
  sent. Who may change which setting stays the server's rule (the owner any, a co-builder all but `owner_character`).
  The same call as the TypeScript SDK's `patchWorld` and the Unity and Godot SDKs'.
- **A new world on a player's account, from C++.** `OWClient::CreateAccountWorld(name, options, done)` sends
  `POST /account/worlds` with the account token as its Bearer and answers an `OWAccountWorldCreated`: the world's row
  as `ListAccountWorlds` lists it, and its full write key once, in `key`. `OWCreateAccountWorldOptions` carries the
  account PIN (`pin`, which an account with none must send with its first world), the key's name (`key_name`) and the
  folder format's provenance lines (`source`, `producer`), each sent only when given. The token must reach the whole
  account (one the person made on their account page): a token from Sign in with OnlyWorlds reads worlds only, and
  the server refuses it here. The same call as the TypeScript SDK's `createAccountWorld` and the Unity and Godot
  SDKs'.
- **An element taken out of a world, from C++.** `OWWorld::Remove(id)` takes an element out of a world held in
  memory, under every type that holds the id, so the writers no longer write it; the static
  `OWWorld::DeleteElement(path, id, error)` removes its file from the world folder on disk, in whichever type folder
  holds it, searching only the folders and files the folder reader reads, and refusing a folder whose `elements/`,
  `spatial/` or `world.json` is spelled in another case. A game that keeps its world in a folder removes the creature
  that died with the two. The same as the Unity SDK's `OWFolderWriter.DeleteElement` and the Godot SDK's
  `OWWorld.remove_element` and `delete_element`.
- `OWAccountWorldKey::ended`: a key that is not kept and whose sign-in token has ended, as the server serves it on
  each key of an account world.
- **An edit session on Blueprints: `UOWEdit` and the `CommitEdit` node.** `BeginEdit(ElementJson)` starts a session
  on an element right after a read node read it, and keeps it in a variable the graph holds. Change it with
  `SetString`, `SetInt`, `SetNumber`, `SetBool`, `SetLink` (one id, `""` clears it), `SetIds` (a whole link list),
  `ClearField` and `SetJson` (any value as JSON text). Or edit a struct (`FOWCharacter`, …) with Break and Make, write
  it back with `Get<Type>Json`, and lay it over the held element with `MergeJson`, which keeps the extensions and the
  read's seal and changes nothing the struct did not change. `CommitEdit(Config, Edit, Type)` is an async node on the
  same config the graph's read nodes take. It patches only the fields that changed, with the read's `left_out_seal`,
  and starts the session again from what it sent. It sends nothing when nothing changed. A failure, or a write that
  became a proposal (`Error.bIsProposed`, as on `PatchElement`), keeps the edits pending. `BuildPatchJson`,
  `HasChanges` and `GetChangedFields` show what a commit would send, and `Rebase` drops it. Sending a whole element
  read a while ago undoes what anyone else wrote since. This is the Blueprint way to save an element without doing
  that. The core's `OWEdit` does the work.
- **The calendar's second half on Blueprints, ten pure nodes on `UOWCalendars`.** They take the same world and
  `CalendarId` as `FormatStep`. `ParseDate` reads a typed date back to a step (`bHasNow` and `Now` for a date with no
  year; `Error` in the TypeScript SDK's words). `AbsYearForEraYear` is the inverse of a breakdown's year.
  `FormatDuration` and `ApproxYearLength` give a span in words. `MonthStartSteps` and `EraDomains` answer arrays of
  the new `FOWMonthStart` and `FOWEraDomain`, an open side of a range as `bHasLo` or `bHasHi` false.
  `FormatYearLabel` and `FormatMidLabel` give a timeline's labels. `GetSpeakingCalendar` returns the calendar the
  world's own `x_calendar` names, else its only one. `ValidateCalendar(CalendarJson)` lists what a calendar builder
  says is wrong with a raw `atlas_calendar` object. `CalendarId` `""` still means the world's only calendar, as it
  did in 0.24.0. The automation test holds each node to the core on every input of the shared calendar vectors.
- **The draught on Blueprints: `ReadDraught(Config, CharacterId, Policy)`.** It reads what one Character knows in one
  read, for an NPC that speaks only from that. It answers the packet as JSON text, the form the other read nodes
  answer in. `FOWDraughtPolicy` holds the sections, the mode, `AsOf`, `Budget` and `Depth` (each with its `bHas`
  flag), `Undated`, `Since`, `bCompact` and a lens.
- **The raw request on Blueprints: `SendRequest(Config, Method, Path, Options)`.** It sends any route of the API on
  the config's own key, PIN, world and header rules. Use it for a route no node here makes yet. It answers the body
  as JSON text with the HTTP `Status` beside it, so a 304 under `Options.IfNoneMatch` can be told from a 204 (both
  answer `"null"`). `FOWRequestOptions` holds the query, a body as JSON text (sent as given, nothing cleaned),
  `Idempotency-Key`, `If-Match`, `If-None-Match`, the write headers to ask for, and how an account token sends the
  route (`EOWAccountTokenRoute`). A body that is not JSON text is refused before anything is sent.

## [0.24.0] - 2026-12-12

A minor release because it adds public C++ API: the calendar's second half (a typed date read back to a step with
`OWCalendar::ParseDate`, a calendar checked with `ValidateValue`, `AbsYearForEraYear`, a span in words with
`FormatDuration` and `ApproxYearLength`, each month's first step and each era's range with `MonthStartSteps` and
`EraDomains`, a timeline's labels with `FormatYearLabel` and `FormatMidLabel`, and the calendar a person chose with
`ResolveCalendar` and `ResolveCalendarNeverChosen`), an edit session that sends only the fields that changed
(`OWEdit`), any route of the API on the client's own rules (`OWClient::Request`), and what one Character knows in one
read (`OWClient::Draught`). No Blueprint node is new in this release: all of it is reached from C++. The core's wire
test also follows the API document's newest world-key fields, which this SDK does not read.

### Added

- **A typed date read back to a step: `OWCalendar::ParseDate`, and a calendar checked for the person who builds it:
  `OWCalendar::ValidateValue`.** `ParseDate(calendar, "12 Frostwane 454 AE", now)` answers an `OWCalendarParse`: a
  step, or an error in the TypeScript SDK's words. A bare whole number is always the raw step; otherwise the
  calendar's own words are matched without regard to case (its eras, intercalary days, months and weekday names), a
  date with no year reads in the year of `now` (an error with no `now`, never a guess), and a weekday beside a whole
  date must be that date's own. `ValidateValue` lists, in the TypeScript SDK's order and words, what is wrong with a
  raw `atlas_calendar` object (eras that overlap, a week with too few day names, a size bound passed), where
  `ReadValue` only refuses one; a calendar as read is checked as `ValidateValue(cal.raw)`. `AbsYearForEraYear` is
  `DisplayYear`'s inverse. Parity with the TypeScript SDK 4.220.1 and the Unity and Godot SDKs: their shared calendar
  vectors (`tests/data/calendar_parity.json`: 19,857 parses, 250 era years, 162 validations) and 400 seeded calendars
  with a week (`tests/data/weekday-parse.json`, 4,000 answers), the same bytes as both SDKs' copies, replayed whole.
  Where this SDK answers otherwise the tests name it: an abbrev that is not a string is no word to match (the
  TypeScript SDK throws there), a number past 2^53 reads exactly and one past a 64-bit integer is unrecognized, and a
  final capital sigma lowers to σ.
- **A span in words: `OWCalendar::FormatDuration`, and the year's base length: `OWCalendar::ApproxYearLength`.**
  `FormatDuration(calendar, 1095)` reads "3 years" on a calendar whose year is 365 days, "12 days" under a year (to
  two decimals, a whole count as it is), its sign dropped; the step word is the calendar's `step_name`, else its
  grain. `ApproxYearLength` is the year's length with leap days left out, or none on a calendar with no year, the
  threshold an axis zooms past. Both take a missing calendar too (steps, no year). Parity with the TypeScript SDK
  4.220.1 on the same vectors: 2,955 durations, each fraction read at its exact bits, and the 64 calendars' year
  lengths.
- **Each month's first step in a year: `OWCalendar::MonthStartSteps`, and each era's range: `OWCalendar::EraDomains`.**
  `MonthStartSteps(calendar, year)` gives `OWMonthStart` rows (the month, its name, its first step) past the
  intercalary days that fall before each month that year, found by arithmetic, never by listing the year's days: the
  ticks of a timeline, or a date picker's month grid. `EraDomains` gives each era's `OWEraDomain` (its first step
  and the first step past it, either absent where the range is open), in order of start, and `EraForStep` now picks
  among them. Parity with the TypeScript SDK 4.220.1 on the same vectors: 1,280 years of month starts.
- **A timeline's labels: `OWCalendar::FormatYearLabel` and `OWCalendar::FormatMidLabel`.** The year label is the
  compact tick of an axis zoomed wide ("454 AE": the era's year and its abbrev, or its name; the year alone outside
  every era); the mid label the denser tick ("11 Greening 454", "Hearthmoot 454"), with no era word. A missing
  calendar, or a date past the exact range, prints the bare step. Parity with the TypeScript SDK 4.220.1 on the same
  vectors: 4,773 steps, each label read, an era word that is falsy as JavaScript reads it (an abbrev of `""`, `0` or
  `false`) left out as the TypeScript SDK leaves it.
- **The calendar a person chose: `OWCalendar::ResolveCalendar` and `OWCalendar::ResolveCalendarNeverChosen`.**
  `ResolveCalendar(elements, id)` gives the calendar on the element of that id, or none for no id (`std::nullopt`,
  a choice of none), an id no element with a calendar has (an element whose id is not a string never matches), or a
  calendar that does not read: bare numbers, never another calendar in its place. `ResolveCalendarNeverChosen`, for a
  person who never chose, gives the world's only calendar when asked to fall back to it. `SpeakingCalendar` is what
  the world names; these are the person's own pick, which a tool may keep over it. Parity with the TypeScript SDK
  4.220.1 on the same vectors: 784 resolutions over seven element lists, the 280 whose options object or number id
  no call here takes counted apart, and two where a number id reads as `""`.
- **Saving an element you read, sending only what changed: `OWEdit`.** `OWEdit::Begin(body)` right after a read
  holds the element; change it through `Element()`, and `Commit(client, type, done)` patches only the fields that
  changed (`OWClient::Patch`): a field cleared to null goes as an explicit null, a key added goes, the server's own
  keys and a key taken out never do, a text field the read held moving between null and `""` is no change, and values
  compare deep and by value (`180` and `180.0` alike). Nothing is sent when nothing changed. A patch that sends anything
  carries the read's `left_out_seal`, so a link hidden from you at the read is not removed by the save. After a patch
  that lands, the session starts again from the element as it was sent, and a change made while the patch was in
  flight stays pending; a failed commit or a proposal keeps the edits. A known-of stub is refused at `Begin`.
  `BuildPatch`, `HasChanges`, `ChangedFields` and `Rebase` beside it. Follows the Unity and Godot SDKs' `OWEdit`.
- **Any route of the API on the client's own rules: `OWClient::Request`.** `Request(method, path, options, done)`
  reaches a route no typed call here makes yet, with the key, the PIN only where the server checks it (any method but
  GET, `GET /me`, and every request of a legacy key) and an account token's or a keyless client's refusals exactly as
  the typed calls have them. `OWRequestOptions` holds the query (sent as given), the body (any JSON value, sent as
  given and never cleaned), `idempotency_key`, `if_match`, `if_none_match` (a 304 then answers null with the response
  beside it), the write headers (`write` for `X-OW-Agent` on an agent client, `element_write` for `X-OW-Client`),
  `proposable`, `world_read`, `account_token` (`OWAccountTokenRoute::Path` or `World`) and `auth`. It answers the body
  as served, or null for an empty one. Refused, nothing sent: a method other than the five in capitals, a path that
  does not start with `/` or carries a `?` or a `#`, a body on a GET, a negative `if_match`, a body JSON cannot carry.
  Follows the TypeScript SDK's `request` and the Unity SDK's `RequestAsync`.
- **What one Character knows, in one read: `OWClient::Draught`.** `Draught(character_id, policy, done)` reads
  `GET /character/{id}/context`, the packet an NPC can speak from: her element, what she holds, the Events she was in,
  the Narratives she knows, everything else that names her, her sheet, what changed around her, with the world's name
  and calendar beside, answered as served (a JSON object, the compact shape too). `OWDraughtPolicy` holds `components`,
  `mode`, `as_of`, `undated`, `since`, `budget`, `depth`, `compact` and `lens`, sent in the TypeScript SDK's order;
  `compact` is always sent, `false` when left so, so the packet keeps its full shape whatever the server's own default.
  A read: a world key goes without its PIN; an account token or no key with a world set reads it with `world=`.
  Refused, nothing sent: an id that is not one path segment, a component that is empty or holds a comma. Follows the
  TypeScript SDK's `draught` and the Unity SDK's `DraughtAsync`.

## [0.23.0] - 2026-12-12

A minor release because it adds public API: the server can keep a key's place in the change feed, read by `Changes`
from `OWKept::Place` and moved with `OWClient::KeepMyPlace` (and the `KeepMyPlace` Blueprint node), and a tools-list
row may name the only worlds it opens (`OWToolOpen::worlds`). It also follows the standard through serials 157, 158
and 159, so folder exports now stamp `format_version` 0.3.31, and says what `FOWFileRow::AddedByName` holds for a
reader who sees no usernames.

### Added

- **A tools-list row can name the only worlds it opens: `OWToolOpen::worlds`**, read from the row's `open.worlds`, a
  list of world ids in lower case. The Open with menu offers such a row only on those worlds and their elements, on a
  member's menu and a public page alike; absent or `null`, it opens any world. A `worlds` that is not `null` or a
  non-empty list of distinct world ids in lower case is refused by name, before the row's rung is read; an id with a
  trailing newline is no id. `codegen/generate_tools.py` bakes the key when a row carries it (no row of the pinned
  list does today, so `OWTools::All()` is unchanged). Parity with the TypeScript SDK 4.250.0, its test vector ported:
  the shared openers fixture at 125 cases, the same bytes as the TypeScript SDK's, the Python package's and the Unity
  SDK's.
- **The kept place: the server keeps a key's place in the change feed, for a session that keeps nothing itself.**
  `Changes` with `since` set to `OWKept::Place` (`"kept"`) reads from it, and each such page carries
  `OWChangesPage::kept` (an `OWKept`: `from`, `why`, `token`), absent on any other read. Once a walk's changes are
  taken in, `OWClient::KeepMyPlace(cursor)` sends the cursor of its last page to `POST /me/kept` and answers an
  `OWKeptMove` (`moved`, `why`, `kept_cursor`); `moved` false is an answer with its `why`, never an error. A read key
  is enough; a write key sends its PIN. An empty cursor, an account token and a keyless client are refused before
  anything is sent. `Me`'s body now carries `kept_cursor`, the place as an ordinary cursor. On Blueprints:
  `FOWChangesPage` gains `bHasKept` and `Kept` (`FOWKept`), and the `KeepMyPlace` node (`UOWClientKeepPlace`) answers
  an `FOWKeptMove`. Parity with the TypeScript SDK 4.251.0, its test vector ported.

### Documented

- **The API document re-vendored for the kept place**: `POST /api/v2/me/kept`, a change feed page's `kept`, and
  `kept_cursor` on `GET /me`; the wire test holds the new call and both answers to it, every key both ways.
- **`FOWFileRow::AddedByName` says what a reader who sees no usernames is served.** On onlyworlds.com a reader the
  world's member list shows no usernames (anyone but the owner and the co-builders) reads "a member" for a person
  member's file and "the owner" for the owner's own, since 2026-12-11. `AddedByMembership` and `bAddedByOwner` say
  whose file it is; the name is for showing. Parity with the TypeScript SDK's note on `OwFileAddedBy.name`.

### Changed

- **Schema pin to serial 159** (`v0.34.1-dist.159`). The standard adds a presentation file, `phrases.json`: a short
  phrase for each end of a link field, for a tool that draws links as lines. This plugin does not read it. No schema
  file moved; the generated files changed in their serial stamp only.
- **Schema pin to serial 158** (`v0.34.1-dist.158`) and folder exports stamp `format_version` 0.3.31. The standard
  now rules that an extension key holding `null` reads as the key left out (a reader reads the two alike; a writer may
  keep the `null` or leave the key out), and lists `date_labels`, a key the platform's MCP server adds to a body it
  serves, as derived: not a field of the world, never sent in a write. No schema file moved; the generated files
  changed in their serial stamp only, and `OWFields::IsOwnField` already left `date_labels` out.
- **Schema pin to serial 157** (`v0.34.1-dist.157`): prose only. The standard's README now says onlyworlds.com serves
  `left_out_seal`, and its report profile no longer says a keeper may move an element's maker. No schema file moved;
  the generated files changed in their serial stamp only. A body this plugin read keeps its seal through a whole
  write, a folder and an export as before, and an element merged with `MergeElementJson` keeps it; a Blueprint
  struct's JSON sent alone carries none (the reference says so).

## [0.22.0] - 2026-12-09

A minor release, for one public call: `OnlyWorlds::OWFolderExport::ExportFile`, which writes the file an owner
downloads from a world's page on onlyworlds.com as a world folder, by the rules `Export` follows, with the file's own
provenance.

### Added

- **The downloaded world written as a world folder, in the core.** `OnlyWorlds::OWFolderExport::ExportFile(path,
  folder)` takes the file an owner downloads from their world's page on onlyworlds.com (Export world, the file
  `OWWorldExport` reads) and writes it as a world folder, so a game keeps the world it was handed offline in the
  standard's own form. It answers the same `OWFolderExportReport` as `Export`, at once: it needs no key and no
  connection. The folder is the one `Export` writes from the API, by the same rules: each body as the file holds it,
  a known-of stub without its unset fields, `world.json` the file's world block with every key it carries (the now
  renamed `time_current`, `format_version` added), and within a type one id given twice written once, from its last
  body. The file's maker is the folder's maker: the world block's `producer`, `source`, `exported_as` and `origin` are
  written as the file gives them, and a file with none gives a folder with none. A folder is born whole or not at all,
  so what the reader would skip is refused here, nothing written: an element with no id, a group that is not one of
  the 22 type words (even when its bodies declare one), a group that is not a list, an entry that is not an object,
  an `elements` that is not an object; and so is everything `Export` refuses (one id under two types, an id that
  cannot be a file name, two names one once case is folded, a folder that is not empty), and a file the reader
  refuses, in the reader's words. Map images are not fetched: the folder keeps each Map's `image_url`. For
  schema-dist's `example/world-export.json` the folder is byte for byte the one the Unity SDK's
  `OWFolderExport.ExportFileAsync` writes with media off. C++ only for now: no Blueprint node yet.

## [0.21.2] - 2026-12-09

A patch release: no public API is added. A world handed one id twice in one type keeps the last body, written once;
one id under two or more types is written under none, the write naming it. An agent client sends `X-OW-Agent` on
propose, accept and review. The schema pin moves to `v0.34.1-dist.156` and folder exports stamp `format_version`
0.3.30. On a Windows that takes `COM¹` to `LPT³` for devices (Windows 10, Windows Server), a world holding such an id
is refused whole, never half written. Parity with the TypeScript SDK 4.241.0.

### Changed

- Schema pin to `v0.34.1-dist.156` (`8dd364d`); canonical 00.34.01 unchanged. No field or type moved, so the
  generated files (three of them the plugin's `OWModels*`) change only in their header lines. Folder exports now stamp
  `format_version` 0.3.30, the version that says a world file's name check refuses the 22 device names and no other
  (`com0`, `lpt0` and `com` or `lpt` with a superscript digit are written), that an id given twice in one type is one
  element, as it was last given, and that an id given under two or more types is written under none of them (both
  under Fixed), and that of three or more elements still one name once folded, a writer names at least the two whose
  ids come first in code point order. The core already did all four, so nothing it writes changes. Its shared cases
  grow to 39 refused and 16 written ids (`unsafe-ids.cases.json`) and 21 and 12 (`case-collide.cases.json`), and
  `one-id-twice.cases.json` (3 and 5) is now read from the vendored distribution, held to its `MANIFEST.json`, in
  place of the copy in `tests/data/`. Every row passes.

### Fixed

- **One id given to a world under two or more types is written under none of them, and the write names it**
  (folder spec §4, ruled for the next serial: those are two elements, since an element does not change its type, and a
  writer cannot pick one). Before, `OWWorld::WriteFolder` and `Pack` wrote one file in each type folder
  (`elements/character/ann--dup1.json` and `elements/location/bob--dup1.json`), a folder every reader then reads as one
  id held twice. Now `WriteRefusal` names the id and its types in code point order, as `Element id dup1 was given
  under both character and location; nothing was written.` (three or more: `under character, location and pin`), and
  `WriteFolder` (false, the same line in `error`) and `Pack` write nothing for the world, as for any other refusal. It
  counts an element the world read too, so a new element on an id read under another type is refused; a folder read
  with such a fork and written back unedited is written as read (the reader's `errors` names it). `OWFolderExport::Export` already
  refused it, in its own words. The shared cases (`one-id-twice.cases.json`, eight) are the distribution's since
  serial 156 (under Changed).
- **A world handed one id twice in one type keeps the last body, written once** (folder spec §4, "one id handed to a
  writer twice in one type", ruled for the next serial; its reason is §4.2's capture rule, where a walk of the API
  meets an element a second time when it was written during the walk). Before, `OWWorld::WriteFolder` and `Pack`
  wrote two files for one id (`ann--dup1.json` and `bob--dup1.json`), `Get` served the first body, and two such
  bodies with no name were refused in case-collision words that misnamed the cause. Now `OWWorld::Add` with an id the
  world already holds in that type replaces the element held (moved to the end of `elements`; `Get` serves the new
  one), so the writer writes one file for the id, from the last body, and file names are made among the bodies left:
  a dropped body takes no name (`aaaa-11111111` Bob, `bbbb-11111111` Bob, then `aaaa-11111111` Ann gives
  `ann--11111111.json` and `bob--11111111.json`). When the element held was read from a file, or already written,
  the new body keeps that file, as an edit would. One id in two types is two elements, and refused (the entry above). `OWFolderExport::Export`
  already kept the last. The five shared cases are the distribution's since serial 156 (under Changed).
- **An agent client says so on propose, accept and review too.** With `OWClientConfig::agent` (`bAgent` on the
  Blueprint nodes' config), `Propose`, `AcceptProposal` and `ReviewNewElement` now send `X-OW-Agent`, which
  onlyworlds.com's API document declares on them, so a proposal records the agent's door (`via`) instead of `api`, as
  an element write does. `X-OW-Client` goes with them as before. `DeclineProposal` and `WithdrawProposal` still send
  neither: the document declares neither there. A client without `agent` sends what it sent before. (The TypeScript
  SDK's hide and unhide take the header too; this SDK has no hide or unhide.) The core's wire test now holds the
  other way too: every call the agent client makes to an operation the document declares `X-OW-Agent` on carries it,
  read per operation from the document (it failed on these three before the fix). Parity with the TypeScript SDK
  4.240.3, its test vectors ported.

## [0.21.1] - 2026-12-09

A patch release: no public API is added and nothing a game sends changes. The schema pin moves two serials, to
`v0.34.1-dist.155`, and folder exports stamp `format_version` 0.3.29; a copy's `left_out_seal`, which the platform
does not serve yet, is held by a test to stay with its copy. Parity with the TypeScript SDK 4.240.0.

### Changed

- Schema pin to `v0.34.1-dist.155` (`9c80552`); canonical 00.34.01 unchanged. No field or type moved, so the
  generated files change only in their header lines. `server_fields.json` gains a fourth list, `sent_back`: the keys
  a tool sends back with a write. Its one key, `left_out_seal`, is an opaque string the platform will put in a copy
  of an element served to a reader who is not served all of the world; it names, sealed, the ids that copy leaves
  out, and it is not a field of the world (the own-fields cases gain a 15th saying so). Folder exports now stamp
  `format_version` 0.3.29, the version that lets an element's file keep the key with that copy's values. For a game
  nothing changes in what the plugin sends: a read element's `left_out_seal` stays with its copy, through the folder
  reader and writer, an export and a write's body, as any key the plugin does not know does; a test now holds it in
  the core, from the dist's own case. A Blueprint struct
  holds schema fields only, so its JSON alone carries no seal, as it carries no `x_` key: merge it into the element
  as read (`MergeElementJson`) to keep both. The platform does not serve the key yet.
- Schema pin to `v0.34.1-dist.154` (`78a0252`); canonical 00.34.01 unchanged. No field or type moved, so the
  generated files change only in their header lines. The folder writers' shared unsafe-id cases now write two more
  ids (`abc` with U+FFFD, `abc` with an emoji: 24 refused, 7 written), and the two ids holding half of a surrogate
  pair move to a file of their own. Folder exports now stamp `format_version` 0.3.28, the version that says a world
  file's name check refuses a name that is not well-formed Unicode; the writer already refused such an id, so nothing
  else a writer writes changed.
- The writer's shared cases gain `lone-surrogate-ids.cases.json` from the vendored schema-dist (held to its
  `MANIFEST.json`, 2 refused): the core's JSON reader keeps each half as the file spells it, so both ids reach the
  writer and are refused in the file's words, with nothing written.

## [0.21.0] - 2026-12-07

A minor release because it adds public API (below). A refused link now names the element it points at
(`OWApiError::LinkTarget()`, and on Blueprints `FOWApiError`'s `LinkTargetType` and `LinkTargetId`), a Blueprint
error carries the fields refusal the C++ core already read, and the wire test fails on any key of the server's error
answer the plugin neither reads nor names. Parity with the TypeScript SDK 4.237.0.

### Added

- **`OWApiError::LinkTarget()`: the element a refused link names.** A 400 `invalid_link` carries `target_type` (the
  element's type slug) and `target_id`, and `LinkTarget()` reads them as an `OWLinkTarget` (`type`, `id`), on a bulk
  slot's error too; absent for any other error, or when either key is missing. The server answers alike for an
  element the world does not hold and one the caller may not link to, so it names the element and never says which.
  On Blueprints, `FOWApiError` carries it as `LinkTargetType` and `LinkTargetId` (empty when none), on a bulk slot's
  `Error` too. Parity with the TypeScript SDK 4.237.0, its test
  vector ported.
- **The fields refusal on Blueprints**: `FOWApiError` carries what the core's `OWApiError::FieldsRefusal()` reads, on
  a 422 whose `Param` is `fields`: `UnknownFields` and `AllowedFields` (each a list of names), and `TypesWithField`, a
  list of `FOWTypesWithField` rows (`Name`, `Types`) in the order served, since a Blueprint map cannot hold a list.
  Empty on any other error, and on a bulk slot's `Error` too. A Blueprint game meets what C++ meets; until now it read
  them from `RawBody` alone. Parity with the TypeScript SDK 4.179.0 (`fieldsRefusal`).

### Changed

- Tests only: the wire fixture is the Unity SDK's newest, which records the error envelope's keys (`error_keys`, the
  API document's `Error.error` properties), and `tests/test_client_wire.cpp` fails on a key the document declares that
  the core's `OWApiError` does not read, and on a key it names that the document no longer declares. Each key named as
  read is driven through `OWApiError::FromResponse` on an answer that carries it. `refusals` (an AI use's refused
  answers) and the three keys of its rows (the fixture's names go one level down, `refusals[].word`) are named as not
  read: only the AI uses answer `answer_not_parsed`, and this SDK makes no AI call. Before this, a new envelope key
  moved only the fixture's stamp.

## [0.20.0] - 2026-12-06

A minor release because it adds public API (below). A game can ask what links to an element (`OWClient::Backlinks`
and its Blueprint node), and whether a key in an element body is one of the world's own fields
(`OWFields::IsOwnField`, with the server's keys and the extension prefixes as data, in the C++ core). The plugin
follows serial 153 of the standard, and folder exports stamp format 0.3.27. `OWMessage::ThreadOf` lists messages
only, and public text names the server as a reader meets it. Parity with the TypeScript SDK 4.236.0.

### Added

- **`OWFields::IsOwnField(type, key)`: whether a key in an element body is one of the world's own fields**, the rule
  schema-dist states from serial 153: the fields the schema lists for the type, each under the key it has in a body,
  and any key with an extension prefix, matched as written; never `world`, a key the server adds, or a mark
  (`hidden`, `known_of`, `x_served_trimmed`), whatever its prefix. A type the schema does not know has only its
  prefixed keys. A game that shows or publishes an element's fields asks it of each key. Beside it in `OWFields.h`,
  generated from the distribution's `server_fields.json`: `ServerFields()` (the nine keys the server adds) and
  `ExtensionPrefixes()` (`x_`, `atlas_`, `shadow_`). Held to the distribution's 14 own-fields cases. In the C++ core
  only; a Blueprint node is not part of this change. Parity with the TypeScript SDK 4.236.0 (`isOwnField`,
  `SERVER_FIELDS`, `EXTENSION_PREFIXES`).
- **`OWClient::Backlinks(type, id, options)`: what links to an element**, one page of the server's
  `GET /{type}/{id}/backlinks`, an `OWBacklinks`, and its Blueprint node `UOWClientBacklinks::ReadBacklinks`
  (an `FOWBacklinks`). Its rows (`OWBacklinkRow`) are the elements you can read, of every type, that name the
  element in a link field or as a Pin's `element`: a short head with `via`, the fields that carry the id, and any
  other key the row carries in `extra`. The first page adds `counts` (every type that can link here, zeros
  included, each an `OWBacklinkCount`) and `total`. `OWBacklinksOptions` takes `source_type` (one type), `field`
  and `fields` (with it), `limit`, `cursor` and `view_as`. It reads as `List` does: a world key, or with `world` set
  an account token or no key on an open world. Parity with the TypeScript SDK 4.235.0, its test vectors ported.
- `AGENTS.md` at the repository's root: for an AI working in a project that uses the plugin, what it is, how to try it with no account, where to read next and what not to invent. The README links the docs' games page, and its docs links point at docs.onlyworlds.com.

### Changed

- **Public text names the server as a reader meets it.** The doc comments, the Blueprint tooltips, `docs/reference.md`
  and the transport's refusal of a redirect now say "the server" or "the API document" where they used the server's
  internal name. Only the name and the words a sentence needs changed; no name in the API was renamed and no
  behaviour changed beyond the message text. Parity with the TypeScript SDK 4.232.1.
- The docs links in `OWSync.h`, `docs/reference.md` and the tests' error bodies point at docs.onlyworlds.com, as the API's `doc_url` now does.
- `OWTools` repinned at the tools list's `56f7b5c` (tools.json sha256 `0c8ac504…`), the list the TypeScript SDK 4.231.3
  and the Python package 0.160.3 bake: OnlyWorlds Parlor is listed, a chat room inside your world. It opens a world
  and needs an account, so the public's world menu says "Needs an account"; it has no element link, so on an element
  of any type (it skips nothing) `OpenersFor` offers its world's link with "Opens the world". Eight rows (from
  seven); every menu the Open with node draws ends with it.
- Schema pin to `v0.34.1-dist.151` (`dc3939a`); canonical 00.34.01 unchanged. No field or type moved, so the
  generated files change only in their header lines. The serial rules what a line in a world's room hangs on: the
  message fixture gains two thread cases and one addressed case, the room fixture `hang_cases` (not read here yet).
- **`OWMessage::ThreadOf` and its Blueprint node `UOWMessages::ThreadOf` list messages only**, as the message profile
  reads at serial 151: the root is in its own thread only when it is a message, so the thread of a board entry is the
  messages under it, and a report or any other Narrative under the root is walked through and left out (a Note already
  was); the node now hands the core every Narrative of the world, so a chain climbs through a report or a board entry.
  Parity with the published fixture of schema-dist dist.151, its two new thread cases the vector, and with the
  TypeScript SDK 4.232.0.
- Schema pin to `v0.34.1-dist.152` (`1917c0b`); canonical 00.34.01 unchanged. No field or type moved, so the
  generated files change only in their header lines. The serial adds the Markdown profile (a world folder as a vault
  of notes for Obsidian), which this plugin does not read, and moves the report page's docs link to
  docs.onlyworlds.com; no fixture the tests read changed.
- Schema pin to `v0.34.1-dist.153` (`dd42da2`); canonical 00.34.01 unchanged. No field or type moved, so the
  generated files change only in their header lines. The serial publishes `server_fields.json`, the keys the server
  adds to an element it serves, and the cases for which keys of an element's body are the world's own fields (folder
  format 0.3.27, a reading rule). Folder exports now stamp `format_version` 0.3.27, as the Python package does from
  0.164.0; nothing else a writer writes changed, and a test holds the stamp to the pinned folder check's.

## [0.19.0] - 2026-12-03

A minor release because it adds public API (below). A player can now sign in with their OnlyWorlds account from the
game, from one Blueprint node or from C++: the game opens their browser on onlyworlds.com, they approve, and the game
gets a read-only token for 30 days that lists their worlds and reads any of them, its change feed included (proven
against onlyworlds.com). An `ow://` link clicked in a browser or a note can now reach the running game
(`UOWLinkListener`), with an opt-in Windows handler in `Extras/ow-link`. An invite link that makes an AI's seat a visit
now says how many days the seat lasts, and the seat when it ends.

### Added

- **The line protocol of `ow://` links handed to a running game, in the C++ core** (`OWLink.h`): the first half of
  opening a link clicked outside the game (in a browser, in a note) inside it, as the Unity SDK's `OWLinkListener` and
  the Godot SDK's do. A small forwarder the operating system runs connects to the game on 127.0.0.1 and sends the link
  as one line; the game answers `ok` or `refused <reason>`. `OnlyWorlds::OWLinkLineReader` reads one connection's line
  from its bytes as they arrive (at most 4096 bytes before the `\n`, one `\r` stripped; `too_long` past that, `no_line`
  at the timeout or when the sender closed with nothing), `OWLink::Hear` reads the line with the address reader
  (`OWAddress::Parse`), so a line that is no address, an HTTP request included, is refused with the profile's own word,
  and `OWLink::AnswerLine` writes the answer. The sender's side is there too (`OWLink::RequestLine`, which never sends a
  line break, and `OWLink::ReadAnswer`), and the listener's words (`OWLinkRefusal`).
- **`UOWLinkListener`: `ow://` links clicked outside the game reach it while it runs, on Blueprints and in C++**, the
  second half, as the Unity SDK's `OWLinkListener` does. `MakeLinkListener(Owner, Port, TimeoutMs)`, then `Start`,
  which answers false and `port_taken` (another game or editor holds the port, or Windows reserves it), `bad_port`,
  `running` or `unavailable`; `Stop`, `GetPort`, `IsRunning`. It binds 127.0.0.1 only, on an IPv4 socket that never
  asks for address reuse, so a second game on the same port hears `port_taken` instead of sharing it. It has no thread:
  the core ticker steps its sockets each frame, up to eight connections at once, and each address it reads reaches
  `OnLink(Address, Line)` on the game thread, or a C++ `Receiver` that answers whether it took it. With nothing bound,
  or with `bTakesLinks` false, a link is answered `refused no_receiver`, so the forwarder tries its next port. A line
  also ends where its sender closes, as in Unity. `Stop` frees the port at once and answers a line still on its way
  `no_receiver`; after each answer the listener reads what the sender still has in flight (up to 64 KiB, 200 ms)
  before it closes, so the close does not reset the answer. `ReadLinkArgument` and `ReadCommandLineLink` read the
  `-OWLink=<link>` a game is started with, and `SendLink` is the C++ sender.
- **A Windows handler for `ow://` links, in `Extras/ow-link`**: the Unity SDK's forwarder and installer, the same
  bytes, with a README for Unreal and an example config that starts the game with `-OWLink={link}`, one argument
  (Unity's example passes the link as a word of its own, which an Unreal Development build opens as a map). Opt-in and
  per user: nothing is registered until you run the installer. `Config/FilterPlugin.ini` keeps the folder in a
  package made by Epic's `BuildPlugin`.
- **Sign in with OnlyWorlds from a game, on Blueprints and in C++** (`OWSignInNodes.h`, over the core's `OWSignIn.h`).
  The async node **SignInWithOnlyWorlds** does the whole flow through onlyworlds.com's one entry for games
  (`worlds-only-games`): it listens on 127.0.0.1 on a port the system picks, fires **On Listening** with the address,
  opens the browser, takes the return at `http://127.0.0.1:<port>/signin/callback`, and trades the code once for a
  token that reads the person's worlds and nothing else, for 30 days. **On Success** gives the token, its id, its end
  (`ExpiresAt`, and `ExpiresAtUnix` read with its microseconds and offset) and the person's username; **On Failure** a
  reason to switch on (`Cancelled`, `TimedOut`, `Stopped`, `NoListener`, `NoBrowser`, `NotReadOnly`, `InvalidGrant`,
  `RateLimited`, `Offline`, `StateMismatch`, `Failed`). Exactly one of them fires, once: the first return claims the
  sign-in and clears its timer, a second return is served the same page with no second exchange, and a token that
  arrives after **Stop** is revoked with itself as its bearer. A browser that cannot open fires **On Browser Failed**
  and the wait goes on, so the person can open the address by hand. An answer that is not read-only fails
  `NotReadOnly`, and its token's own revoke is sent. The listener answers anything else 404, takes a request head of
  at most 8 KiB and 10 s, serves at most 16 connections at once, drains each before closing it, and logs nothing.
  The state and the PKCE verifier come from Windows' `BCryptGenRandom`.
- **The account's worlds and the token's own revoke**: `OWClient::ListAccountWorlds` and **ListAccountWorlds**
  (`GET /account/worlds`; a game's token is sent no keys, and the rows say so), `OWClient::RevokeAccountToken` and
  **RevokeAccountToken** (sign-out, `DELETE /account/tokens/{id}`), and `NeedsSignIn` (a 401 `key_revoked` or
  `invalid_credentials`: offer the sign-in again) with **IsSignInExpired**. Layer A, for a tool with an entry of its
  own, is in the core: `OWSignIn::Begin` and `OWSignIn::Complete`, as the Unity SDK's two calls.
- **A visit of seven days, read where a join shows it.** onlyworlds.com's AI link can now be a visit, a seat that
  ends by itself seven days after the AI joins. A join preview reads how long (`OWJoinPreview::visit_days`, absent for
  a seat that stays, and `IsVisit()`; `bIsVisit` and `VisitDays` on `FOWJoinPreview`), and an AI's join reads when its
  seat ends (`OWJoinSeat::ends_at`, ISO 8601, absent for a seat that stays; `EndsAt` on `FOWJoinSeat`, `""` for none).
  `Me`, `Members` and the join's front door answer the body as served, so their new keys (`ends_at`,
  `front_door.charter_text`, `front_door.charter_text_more`) reach a game without a change here. Parity with the
  TypeScript SDK 4.230.0; the preview's keys and the seat's are held to onlyworlds.com's API document both ways
  (`tests/test_client_wire.cpp`).

### Changed

- **The change feed on an account token.** `Changes` and `ChangesHead` (and so `ReadChanges`, `ReadChangesHead` and the
  world cache's sync, which go through them) now send an account token's reads with `world=<id>`, the world the client's
  `world` names, and the token as the Bearer, as onlyworlds.com serves the feed to a person's own access there; without
  a world they are refused, nothing sent, as before. They were refused on an account token outright. A world key's
  feed is unchanged. Parity with the TypeScript SDK 4.229.0, its test vector ported.
- **The module depends on `Sockets` in every project**, not only in this repository's test build. A game links no new
  module for it: the engine's `Engine` module already depends on `Sockets`.

### Fixed

- **A name that holds half of a surrogate pair is refused, in words, instead of throwing.** The archive's name check
  (`OWWorldArchive::SegmentFault`, and so `NameFault`, the packer and the folder writer's id check) now refuses a name
  or an id that is not well-formed Unicode, in the TypeScript SDK's words (4.227.1): "is not well-formed Unicode: it
  holds half of a surrogate pair". An element whose id came as `"abc\ud800"` in its JSON, or from an `FString` holding
  one lone unit, made `OWWorld::WriteFolder` (and `UOWWorld::WriteFolder` through it) throw out of the path
  conversion; it now returns false with `character element id "abc\ud800" cannot be a file name: as "abc\ud800.json"
  it is not well-formed Unicode: it holds half of a surrogate pair.`, as for any other id that names no file, and
  `Pack` refuses it with the same line. Before, `Pack` wrote such a name into the archive as bytes no reader accepts.
  A whole pair (an emoji) is one character and passes as before, and so does the replacement character.

## [0.18.0] - 2026-11-30

A minor release because it adds public API (below). The writer follows serial 150's rules: an id is checked as
`<id>.json` whatever the element's name, and folders are stamped 0.3.26.

### Added

- `OnlyWorlds::OWWorldArchive::SegmentFault`: the archive's name check (OW-22) for one name, its reason without the name.

### Changed

- `world.json` is stamped `format_version` 0.3.26 by `OWFolderExport` (`OWFolderExport::FormatVersion`).
- The writer's three case files are read from the vendored schema-dist (`codegen/schema-dist/fixtures/folder-writer/`,
  each held to its `MANIFEST.json`), the same bytes as the TypeScript SDK's and the Python package's:
  `unsafe-ids.cases.json` (24 refused, 5 written), `case-collide.cases.json` (16 and 10, the final sigma beside a
  sigma refused and a code point order pair among the new ones) and `id-tail.cases.json` (9, new as a test; the hand
  rows it replaces are gone). The copies under `tests/data/` are removed.

### Fixed

- **A new element's id is checked as `<id>.json`, whatever the element's name** (folder format 0.3.26, schema-dist
  serial 150). The writer checked the file names it would write instead, so an element named Bob with the id `con`
  was written as `bob--con.json`, though `con.json` is a Windows device name; any id whose part before its first dot
  is a device name (`con`, `Con.txt`, `lpt9`) was written once it had a name. Such an id is now refused, named or
  not, by `OWWorld::WriteRefusal`, and so by `WriteFolder`, `Pack`, `OWFolderExport::Export` and the plugin's
  `UOWWorld::WriteFolder`. No other id changes outcome: a file name made from a name holds no character its id does
  not. A refusal from the archive's name check now gives the TypeScript SDK's words, `character element id "con"
  cannot be a file name: as "con.json" it is a Windows device name.` (before, `its file name "con.json" segment
  'con.json' is a Windows reserved name.`), and `OWWorldArchive::NameFault` says `is a Windows device name` too. An
  empty id keeps the writer's own no-id refusal, which says what to do.

## [0.17.0] - 2026-11-30

A minor release because it adds public API: a world on onlyworlds.com can be written as a world folder. Two
elements whose ids differ only in case beyond ASCII are refused rather than written over one another, and an id
that ends in a character outside ASCII is named as the other packages name it.

### Added

- **A world on onlyworlds.com written as a world folder: the ExportWorldToFolder node, and
  `OnlyWorlds::OWFolderExport::Export` in C++.** It reads the world the key reaches, with GET requests only, and writes
  it as a folder the Python package's `export_world` would write, file for file. A game can ship that offline copy or
  open it later with Open World Folder. The folder's `world.json` says where the copy came from: `source` (the server,
  the world, when), `exported_as` (which part of the world the key reads, when the server can say) and `producer`
  (`onlyworlds-unreal` and this version). A guest's copy keeps the elements it only knows of as such, without their
  empty fields. The folder must not exist or must be empty. It is built beside its place and moved there last, so a
  refused export leaves nothing behind: one element with no id, one id under two types, or an id that cannot be a file
  name refuses the whole export. Map images are not downloaded.

### Changed

- The TypeScript SDK's and the Python package's shared case-collide cases are followed at their 4.225.0 and 0.159.0
  bytes: 23 cases, two new written ones among them (a final sigma beside a sigma in otherwise different ids, and the
  Kelvin sign beside a k), and all pass.

### Fixed

- **An element id that ends in a character outside ASCII is named as the other packages name it.** A world folder's
  file name takes the id's last eight characters; the plugin counted eight UTF-8 bytes, so `a1234567ς` was written as
  `bob--234567ς.json` where the TypeScript SDK and the Python package write `bob--1234567ς.json`, and where their collision
  rule takes the full id (`a1234567K` beside `b1234567k`), it took a short one. It now counts code points.
- **Two elements whose ids differ only beyond ASCII in case are no longer written over one another.**
  `OWWorld::WriteFolder` and `OWWorld::Pack` compared file names with ASCII letters folded
  and nothing else, so two elements of one type such as `Ä1` and `ä1`, or `Σ1` and `σ1`, were written under two file
  names that Windows and macOS take as one file: the second landed over the first, and the folder held one element
  where two were given, with no error. Names are now compared after NFC and simple case folding, the fold the
  `.owworld` reader already uses, and such a pair is refused before anything is written, in the same words as the
  TypeScript SDK and the Python package (`character element ids "Ä1" and "ä1" give the file names "Ä1.json" and
  "ä1.json", which are one name once folded (NFC, then simple case folding), so a case-insensitive disk (NTFS, APFS)
  may keep one file for both.`), and the tests hold their shared cases. `ǅ1` and `ǆ1`, `K1` (the Kelvin sign) and
  `k1`, `ς1` and `σ1`, and an `é1` written two ways (one letter, or `e` and an accent) are refused too; `ß1` and
  `ss1`, and `İ1` and `i1`, are written as two files. An ASCII pair such as `Ab1` and `ab1` was already refused, with a
  message that named one path twice; it now gets the same words. Ids that differ in more than case are written as
  before.

## [0.16.1] - 2026-11-28

A refused element id now says why in the same words as the TypeScript and Python packages, and their
shared cases are held as a test.

### Fixed

- **A refused element id now says why in the same words as the TypeScript and Python packages.** An id holding a colon
  or a control character from U+0000 to U+001F was refused in the archive name check's words (`its file name
  "a:b.json" names a drive`); `OWWorld::WriteRefusal` now checks those itself, in the packages' order (a path
  separator, a colon, a control character, `.` or `..`), and says `it holds a colon.` or `it holds a control
  character.`. The archive's wider name checks still follow in their own words, so an id holding U+007F or U+0080 to
  U+009F, another character Windows refuses or a device name is refused as before. An empty id keeps the writer's
  no-id refusal. The packages' shared cases (`unsafe-ids.cases.json`, TypeScript SDK 4.224.0) are held as a test of
  the core; the one they write and this plugin refuses, `c-` followed by U+007F, is the wider check's.

## [0.16.0] - 2026-11-28

A game opens the world file onlyworlds.com's Export world button downloads, as it opens a world folder, in C++ and
on Blueprints; and a world folder write refuses an element id that cannot be one file name inside the folder, before
writing anything. A minor release because it adds public API (below).

### Added

- **Opening the world file onlyworlds.com hands an owner** (`OWWorldExport.h`, `UOWLibrary::OpenWorldExport`). The
  "Export world" button on a world's page downloads the whole world as one JSON file (`format:
  onlyworlds-world-export`, keel's API spec section 8c). A game now opens it as it opens a world folder: in C++
  `OWWorldExport::ReadFile(path)` (or `Read(bytes, source)`) answers an `OWExportRead` whose `world` is an `OWWorld`,
  with `schema_version` and `exported_at` beside it; on Blueprints **Open World Export** answers a `UOWWorld` and an
  `FOWExportVerdict` (`bAccepted`, `Reason`, `Message`, `WorldId`, `SchemaVersion`, `ExportedAt`), so `GetAllCharacters`
  and the other struct reads work on it unchanged. The folder reader's rules hold: an element with no id that is a
  non-empty string is skipped and named in the world's errors, a body's own type (one of the 22 type slugs) beats the
  group it sits under, a group whose key is not one of the 22 type slugs is not read and is named, of two bodies with
  one id the first is served and the second named, unknown keys are ignored, and each body and the world block are
  kept as given (key order, number texts). A file is refused, with one reason, when it is not there (`no_file`), not a
  JSON object (`not_json`), nested past 200 counted from its top (`too_deep`: the file is one JSON text, so an element
  inside it counts three levels deeper than in a file of its own), of another `format` (`not_an_export`; the older
  shape with the World at the root is one) or without a world id (`no_world_id`). The world is local (the file has no
  api block) and `WriteFolder` writes it as a world folder: `world.json` the world block, its `source` and
  `exported_as` included, each element at its section 3.2 path. Tested on keel's own fixture as schema-dist 149
  carries it (`example/world-export.json`, its bytes held to the dist's manifest) and inline cases, in the core's
  suite and through the plugin. To hold a download in an `OWWorldCache` is not offered: the file carries no change-feed
  cursor to resume a sync from; open it and read it through `UOWElements`.

### Fixed

- **A world folder write refuses an element id that cannot be one file name inside the folder** (empty, `/`, `\`, a
  colon, a control character, `.` or `..`), before writing anything. A new element's id must be one non-empty
  segment, and the file name made from it, short or with the full id, must pass the archive's own name checks
  (`OWWorldArchive::PathFault` and `NameFault`, folder spec §4.7's OW-16 and OW-22, so a drive, a character Windows
  refuses or a device name is refused too). `OWWorld::WriteRefusal` names the type, the id and why, in the words of
  the TypeScript and Python packages (`character element id "a/b" cannot be a file name: it holds a path separator,
  / or \.`); `WriteFolder` returns false with that line and `Pack` is not ok, on Blueprints too, a world opened from
  the onlyworlds.com download included. Such an element takes no path in `ToFiles`. A UUID and an id such as `c-1`
  are written as before.
- **`WriteFolder` holds every resolved path inside the folder**, whatever made the name, and writes nothing when one
  would leave it (the error names the file).

## [0.15.0] - 2026-11-28

A Blueprint game can let a player join a world by an invite link: read the link, show what it opens, redeem it
for a key. The core's join, on Blueprints. A minor release because it adds public API (below).

### Added

- **Joining by invite link on Blueprints** (`OWJoinNodes.h`). A player pastes a link and lands seated in the world
  with a key of their own, from a graph: **Parse Join Link** (`UOWJoin::ParseJoinLink`, pure) reads the code out of
  the pasted text; **PreviewJoin** shows what the code opens before anyone says yes (the world, who invites, the role,
  a person link's note, a glimpse, and at a table the places left and the Characters to pick from, `FOWJoinPreview`);
  **RedeemJoin** turns a player's or an AI agent's code into its key (`FOWJoined`: a player's read key and the
  Character it reads as, or an agent seat's key, secret, seat, front door and reading aids); **AcceptJoin** takes a
  person's link on an account token (`FOWJoinedMembership`). The core's `OWJoin` and `OWClient::AcceptJoin` do the
  work, as in C++ until now. The key is handed over once, on `OnSuccess`: the nodes log nothing, `FOWJoined` leaves
  out the core's `env` and `served` (each holds the key again), and an error from RedeemJoin or AcceptJoin carries
  no body (`RawBody` is `""`, its message says the body was withheld), since a body may hold the key.
- `UOWClientNode::BeginKeyless`, protected: a node's start for a call sent with no key and no client (the join's
  preview and redeem), through the node's transport.

### Fixed

- **The README names the client's async nodes as a graph shows them**: **ReadWorld**, **ReadElement** and
  **ListElements**, where it had written them with spaces. An async node's title is its factory's name as written; a
  plain function's (**Character From Json**, **Open World Folder**) is spaced. A test now holds the join nodes' titles.

## [0.14.0] - 2026-11-28

A game can set an element's image and attach files to it: a portrait, a screenshot, a save. The ten image and
file calls the TypeScript SDK has, in C++ and on Blueprints, where an upload takes bytes or a file's path. A minor
release because it adds public API (below).

### Added

- **Parity with the TypeScript SDK's file and image routes.** A game can set a picture for an element or attach a
  file to one (a screenshot, a save, notes) and read them back. On `OWClient` (`OWMedia.h` holds the types):
  `CreateMediaTicket`, `UploadImage`, `CreateRemovalTicket` and `RemoveImage`; `ListFiles`, `WorldFiles`,
  `CreateFileTicket`, `UploadFile`, `FileDownloadLink` and `RemoveFile`; `OWMedia::FileKindOf`,
  `OWMedia::FileExtensions` and `OWMedia::ObjectKey`; and on `OWApiError`, `IsQuotaExceeded`, `IsFileTooLarge`,
  `IsFilesFull` and `IsNotAuthor`. An upload is two steps: a ticket from the API with the key and its PIN, then the
  bytes straight to the upload host the ticket names, with the ticket as their Bearer and nothing else of the
  client's. Bytes past a ticket's `max_bytes` are refused before any byte is sent (413 `too_large`), and a name whose
  extension the API takes no file with is refused naming the ones it takes. The upload host's refusals arrive with
  their codes; no answer from it names its URL, never the ticket. The TypeScript SDK's files and image tests are
  ported, but for its four `XMLHttpRequest` progress tests (`on_progress` is called once, after success, as the
  TypeScript SDK calls it where there is no `XMLHttpRequest`); every new keel request is held to keel's document.
- **Images and files on Blueprints** (`OWFileNodes.h`): `UploadImage` and `UploadImageFromDisk`, `RemoveImage`,
  `ListElementFiles`, `ListWorldFiles`, `UploadElementFile` and `UploadElementFileFromDisk`, `ReadFileDownloadLink`
  and `RemoveElementFile`. An upload takes an Array of Byte, or a path: the engine's own image nodes write a
  screenshot or a render to disk by path, and the `FromDisk` nodes read that file themselves.

### Changed

- **A request body with no `Content-Type` goes as `application/octet-stream`** (`FOWHttpTransport`). Unreal's curl
  request asserts that a POST or a DELETE names its type or holds only URL-safe bytes, so an upload's raw bytes
  would have stopped the editor and any Development game. Every request to the API already names
  `application/json`, and keeps it.

## [0.13.1] - 2026-11-28

An answer whose connection drops while its body comes in says so: the answer was lost while it was read, with
its status. It was already a transport failure; now its words name what happened.

### Fixed

- **An answer cut off while its body is read says so.** `FOWHttpTransport` already answered such an answer (a body
  short of its `Content-Length`, a chunked body with no last chunk: curl's error 18) as a failure, so the client's
  kind `Transport`, the TypeScript SDK 4.223.1's `OwNetworkError`, but in the engine's words, `no answer: Other`.
  When a status had been read before the connection was lost, the failure now reads `the answer was lost while it
  was read (status 200, Other)`; a request that got no status keeps `no answer: <reason>`. New automation tests,
  `OnlyWorlds.Client.Transport.CutBody.*`, hold that a cut-off answer is a transport failure, never a value or kind
  `Answer`, against a listener of their own on 127.0.0.1; a whole answer read to the end of the connection is the
  value, and a whole body that is not JSON keeps kind `Answer`. The plugin's build adds the engine's `Sockets` module
  only where those tests are compiled (inside this repository), never in a copy of the plugin in another project.

## [0.13.0] - 2026-11-28

Proposed changes in a game, from C++ and on Blueprints: a player's write that became a proposal, its world's queue polled
cheaply by its tag, and the owner's accept and decline. And the wrong-kind refusal names a NaN or an infinity by its
own name. Parity with the TypeScript SDK 4.221.0 and 4.220.2. A minor release because it adds public API (below).

### Added

- **Proposed changes, in C++ and on Blueprints.** A member who may not write an element, or an AI seat in a world that
  takes its writes as proposals, can propose a change, and the world's owner or a co-builder accepts or declines it
  in the game. In C++, `OWClient::Propose`, `ListProposals` (one element's) and `WorldProposals` (the world's queue:
  proposed changes and new elements written as proposed, in one order), `AcceptProposal`, `DeclineProposal`,
  `WithdrawProposal` and `ReviewNewElement`, answering the row as an `OWProposal` (in `OWProposal.h`) with every key
  the API serves, a new element's evidence and expires as the JSON values they are, and every number to the digit;
  `OWProposal::Of` reads the row a write that became a proposal carries in `OWApiError::proposal`. A proposal's
  fields are cleaned and refused as a `Patch` body is, a value of the wrong kind included (`propose:
  character.height is an integer field; 1.5 would be stored as another value.`). The errors that come with them have
  helpers: `IsFieldNotVisible`, `IsTooManyOpen`, `IsStaleProposal` (with `Conflicts()`, each moved field then and
  now, and `Current()`), `IsProposedOnly`, `IsOwnProposal`, `IsNotProposed`, `IsReviewByAnother`,
  `IsReviewMarkEmpty`. On Blueprints, `ProposeChange`, `AcceptProposal`, `DeclineProposal`, `WithdrawProposal`
  (`UOWClientProposal`, answering an `FOWProposal`), `ListElementProposals` and `ListWorldProposals`
  (`UOWClientProposals`, an `FOWProposalPage`), and `AcceptNewElement` and `DeclineNewElement` on `UOWClientWrite`;
  a stale accept's `FOWApiError` carries `Conflicts`. Parity with the Unity SDK's proposal calls and the TypeScript
  SDK's.
- **The proposal lists poll cheaply.** Pass the `ETag` a list answered as the next call's `if_none_match`
  (`IfNoneMatch` on Blueprints), sent exactly as it came: when nothing moved the server answers 304, which reads as
  `unchanged` (`bUnchanged`) with no rows, refunded against the request budget; its `etag` is the 304's own, else
  the tag sent. The client keeps no tag of its own; a 304 to a call that sent none is an error (`GET /world/proposals
  answered 304 Not Modified to a read that sent no If-None-Match: there is no list to return`), and a tag given as
  the empty string is refused before sending (`if_none_match` is absent for none; on Blueprints `IfNoneMatch` `""`
  sends none). Parity with the TypeScript SDK 4.221.0, its two poll cases ported.

### Fixed

- **The wrong-kind refusal names a number that is not finite by its own name.** A NaN or an infinity in an integer or
  a text field was named `null`, as JSON writes it, which read as if `null` had been sent: `create: character.height
  is an integer field; null would be stored as another value.` It now says `NaN would be stored`, and `Infinity` or
  `-Infinity` for the infinities (`OWJsonValue::NonFinite`). Parity with the TypeScript SDK 4.220.2, its test vector
  ported.

## [0.12.1] - 2026-11-28

A standard field's value of the wrong kind is refused before sending (2.5, "7" or `true` in an integer field; a
non-string in a text field), where onlyworlds.com took it and stored another value, from C++ and the Blueprint write
nodes alike. Parity with the TypeScript SDK 4.220.0. A patch release: no public name moves.

### Fixed

- **A value the server would store as another is refused before sending.** The server takes a value of the wrong
  kind with a 200 and changes it: an integer field stores `2.5` as `2`, `"7"` as `7` and `true` as `1`; a text field
  stores a list as `"['a', 'b']"` and `12` as `"12"`. `Create`, `Upsert`, `Patch` and `Bulk` (each item, `bulk:
  items[N]`) now answer kind `Refused`: `patch: character.height is an integer field; 2.5 would be stored as another
  value. Nothing was sent.` (and `... is a text field; 12 is not a string`), the value as `JSON.stringify` writes it
  (a NaN as `null`, refused here before the body's own NaN refusal). An integer field takes a whole number (`2.0`
  and `1e3` are) or null, never a boolean; a text field a string or null, the pin's `element_type` included.
  Extensions, link fields and a type outside the standard are not checked. The Blueprint write nodes meet it
  through the core: a `PartialJson` of `{"height": "7"}` is `OnFailure`, kind `Refused`. Parity with the
  TypeScript SDK 4.220.0, its test vector ported.

## [0.12.0] - 2026-11-28

A request body holding a NaN or an infinity is refused by name, where it was sent as `null`, and a body nested past
256 levels is refused before sending. Parity with the TypeScript SDK 4.219.2 and 4.219.3. A minor release because it
adds public API (below).

### Added

- **`OWJsonValue::NonFinite()`: the NaN or infinity a null was made from.** `OWJsonValue::Number(double)` still makes
  a NaN or an infinity a null, as `JSON.stringify` writes it, and every writer, reader and comparison reads it as the
  null it is; the value now remembers the number, `"NaN"`, `"Infinity"` or `"-Infinity"` (nullptr for any other
  value, a parsed null included), so the client can refuse it by name (below).

### Changed

- **A NaN or an infinity in a request body is refused before sending, by name and with its place**, where it was
  sent as `null`, which cleared the field without a word: onlyworlds.com could not tell it from a `null` that was
  meant. `Create`, `Upsert`, `Patch` and `Bulk` answer kind `Refused`: `a request body holds NaN at x_score, which
  JSON cannot carry: send a finite number, or null to clear the field. Nothing was sent.` The place is read in the
  body as sent, a list index in brackets (`items[1].element.x_weight` in a `Bulk`). `Sanitize` no longer turns such a
  null on a string field into `""`. Parity with the TypeScript SDK 4.219.2, its test vector ported.
- **A request body nested more than 256 deep is refused before sending**, its top counted as 1, where onlyworlds.com
  stops reading a body: `a request body is nested more than 256 deep (an object or list at the top is depth 1), past
  what onlyworlds.com reads. Nothing was sent.` It was sent, and answered 422. The envelope counts: a bulk item's
  element sits at depth 4, so an element 200 deep, the most the server stores counted from the element, is a body 203
  deep and is sent; past 200 in an element is the server's 422 that names its key. A body with both faults is refused
  for its depth. Blueprint nodes are unchanged: their element text is parsed at the standard's 200 and holds no NaN.
  Parity with the TypeScript SDK 4.219.3, its test vector ported (its 200,000-deep case at 5,000: a value that deep is
  copied and freed level by level on the caller's stack, and the test runner held 5,000 and not 7,000 before the
  refusal).

## [0.11.0] - 2026-11-27

An error names the size limit a write passed, in C++ and on Blueprints. Parity with the TypeScript SDK 4.219.0. A
minor release because it adds public API (below).

### Added

- **`OWApiError::Limit()` names the size limit a write passed, and three predicates read it**: `IsElementTooLarge()`
  (`element_bytes`), `IsElementTooManyLinks()` (`element_link_ids`) and `IsExtensionsTooLarge()`
  (`extensions_bytes`), on a call's error and on a failed bulk slot's `error`; on Blueprints, `FOWApiError` gains
  `Limit`, the name as a string (`""` when there is none), a bulk slot's `Error` too. The OnlyWorlds API will add
  `limit` to its three 422 `invalid_request` refusals for size (an element's size, its links, its extension fields),
  as a key of the API document's `info.x-ow-limits`, where the number and its unit are; the code, `param` and the
  message stay as they are. `Limit()` answers any string, so a value this release does not know is read and no
  predicate claims it. Until the API sends the key, `Limit()` is absent and the predicates are false: read the message
  as before. Parity with the TypeScript SDK 4.219.0, its test vector ported.

## [0.10.1] - 2026-11-27

Every string keeps its characters on its way through the plugin: U+FFFE and U+FFFF no longer turn into `?`, so an
element id holding one names its element from a Blueprint node. A patch release: no public name is added.

### Fixed

- **Every string the plugin hands a game, or a game hands the core, keeps its characters as they are.** The plugin
  passes each one between the core (UTF-8) and an `FString` (UTF-16) through `OWConvert::Str` and `OWConvert::Utf8`,
  which used the engine's conversion; that conversion writes `?` for U+FFFE and U+FFFF, both ways. Both are valid in
  JSON and in an element id, so an id holding one changed on its way through a Blueprint node and named no element
  (two cases of the map-space fixture, `code-point-order` and `hand-in-code-point-order`, were left out of the
  plugin's tests for it). The two functions now convert by their own loop, which keeps every Unicode scalar value. With
  it, three rules a stranger may meet:
  - a lone surrogate is kept: the core holds one read from a JSON escape (`"\ud800"`) as WTF-8, and the `FString`
    holds it as its one UTF-16 unit, so it is written back as the same escape (it was `?`);
  - bytes that are not UTF-8 read as U+FFFD, one for each maximal subpart, as the Unicode standard recommends (they
    were `?`); the core's JSON reader refuses such text before it holds it;
  - a string that begins with U+0000 is no longer empty in the `FString`.

  The map-space tests now run both cases, and a row that does not read back through the seam fails its case by name.
  New automation tests: `OnlyWorlds.Convert.EveryScalar` (every scalar value from U+0000 to U+10FFFF both ways),
  `OnlyWorlds.Convert.LoneSurrogates` and `OnlyWorlds.Convert.NotUtf8`.

## [0.10.0] - 2026-11-27

A world held by a game and kept current, in C++ and in Blueprints: `OWWorldCache` and `OWSync` hold one world's
elements and walk the change feed onto them, and `UOWWorldCache` with its three nodes gives a Blueprint the same, one
client per cache so a poll of an unmoved world is answered 304. A minor release because it adds public API (below).

### Added

- **A world held by a game and kept current: `OWWorldCache` and `OWSync` in the core, `UOWWorldCache` and three
  nodes on Blueprints.** The client could read the change feed, but a game had to walk it and apply it by hand, and a
  Blueprint's tip read held no ETag, so every poll was a full one. `OWWorldCache` holds one world's elements (each its
  type and its body whole, as served), where the last sync stopped (`Cursor`, `CursorToken`, `Epoch`, `SyncedAt`) and
  `read_only`; it reads by id, by type and by a link field (`Get`, `OfType`, `Resolve`), keeps itself in a file
  (`WriteFile`, `ReadFile`) and gives the held world as an `OWWorld` (`ToWorld`), so every reader that takes one reads a
  synced world. `OWSync::Baseline` walks every type through the list routes after a tip read, `OWSync::Incremental`
  applies the feed from the cache's own cursor, and `OWSync::HasChanges` asks from one tip read: the rules are the
  Unity and Godot SDKs' `OWSync` (the seq claimed only at a page that says no more, a cursor ahead of the server's head
  walked again and kept, a 409 `resync_required` walked again with `view` dropping and `role` or no reason keeping
  what the new walk does not name, a walk that fails putting the cache back), and keel's
  [changes page](https://onlyworlds.github.io/docs/development/api/changes). Two choices of Unreal's own: a body is
  held under its own id (the row's written into a body with none), so the cache and its `OWWorld` view index one id;
  and a second sync on a cache with one in flight is refused, nothing sent. Each answer is queued and run in turn, so
  a transport that answers inside `Send` walks a long feed with a flat stack. On Blueprints, `UOWWorldCache`
  (`MakeWorldCache`, `OpenWorldCache`, `WriteFile`, `GetHeldWorld`: the held world as a `UOWWorld`, the same object
  across syncs) holds one client, so its tip read sends the last tag and an unmoved head is a 304; the async nodes
  `SyncWorld`, `BaselineWorld` (answering an `FOWSyncResult`) and `HasWorldChanges` fill it.

### Fixed

- **The reference said the live automation tests sat outside the default run.** `RunTests` matches its text anywhere
  in a name, so `RunTests OnlyWorlds` also runs `OnlyWorldsLive.*`, which read production and fail offline; the
  reference now gives `RunTests ^OnlyWorlds.` to leave them out.

## [0.9.0] - 2026-11-27

How an element is shown, in C++ and in Blueprints: `OWViews` reads the schema's views (a list row, a sentence, the
banners and the order of the fields) from a table generated from the vendored `views.json`, and `UOWViews` gives a
Blueprint the same answers, as the Unity and Godot SDKs' views readers do. A minor release because it adds public
API (below).

### Added

- **How an element is shown: `OWViews` in the core and `UOWViews` on Blueprints.** The other OnlyWorlds SDKs read
  schema-dist's `views.json` (presentation data, not the standard): for a report, a charter, a message and a line in a
  room, which field gives the one sentence for a card, a list row or a hover, which fields lead the page and which
  fold, and the marks shown at the head of any element's page. Unreal had no reader for it, so a game drew an
  element's card by hand. `OWViews::ViewOf(element)` answers an `OWView`: the row that matches (or none: the element
  draws as its type), its sentence, its banners (`known_of`, `hidden`, the two review marks, `x_served_trimmed` and the
  row's own) and the fields its page draws in order, a Pin's generic link as one field. A profile's pair matches by
  that profile's own reader (`OWLens::IsRoomElement`, `OWCharter::IsCharterElement`), and a row's own banner mark by
  the room profile's one presence rule, never a second copy of either. Beside it the table as baked (`Version`,
  `Sha256`, `Banners`, `Layouts`, `Rows`) and each type's `SectionFields` and `GenericLinks`. On Blueprints, four pure
  nodes: `ViewOf` over an element's JSON text as served, `ViewOfElement` over an opened world's element,
  `SectionFieldsOf` and `GetViewsTable`, answering flat structs (`FOWView`, `FOWViewRow`, `FOWViewFold`,
  `FOWViewBanner`, `FOWViewLayoutWords`, `FOWViewsTable`; `""` for none). The names are the Unity SDK's `OWViews`'.
- **`codegen/generate_views.py`** bakes the table into `Core/Private/OWViews.generated.cpp` from the pinned
  `views.json`, after checking it as the Godot and Unity SDKs' codegens do (version 3, each row's columns, kinds that
  their profile's reader matches, fields by the walk, defined layouts, no two rows of one kind, the fixture's cites
  at their page lines), and refuses it whole when it fails; it also refuses an empty word the table would read as
  none and a character outside printable ASCII. `--check` runs in CI with the other drift checks, beside
  `codegen/test_generate_views.py` (each refusal on a changed copy, and a one-byte drift). Held by
  `tests/test_views.cpp` to every case of `views.fixture.json` and the other SDKs' vectors, and by the automation tests
  `OnlyWorlds.Views.*`, each node's answer equal to the core's on the same input; no count is pinned.

### Changed

- CI runs `codegen/generate_layout.py --check` and `codegen/generate_layout_3d.py --check` with the other drift checks.
  Each had a `--check` that nothing ran.
- `OnlyWorlds.Graph.Pins` counts the six new structs (74).

## [0.8.0] - 2026-11-27

A Blueprint game reaches a world's maps and its layouts: `UOWMapSpace` reads a Map's geometry, its Pins and Zones,
how a point carries to a parent map and which Pins a reader knows, and `UOWLayout` places a graph's elements by
kind, around one element, or by links in 3D, eleven pure nodes over the C++ core's own readings. A minor release
because it adds public API (below).

### Added

- **A world's maps and its layouts on Blueprints: `UOWMapSpace` and `UOWLayout`, eleven pure nodes over the core's
  readers.** Until now a Blueprint graph could not reach a world's Maps, Zones, Markers and Pins, nor lay out its
  graph: the core had the readings and no node called them. `UOWMapSpace`: `MapSpaceOf` (each Map's frame, each Zone's
  outline from its Markers, each Pin's point, in the Map's own pixels from its bottom left, and what was left aside by
  reason), `LayoutOf` (one Map's layout keys: its method, its ground, the Pins a new lay-out keeps), `CarryOf` (a point
  on a child Map carried onto its parent and each Map above it, in 64-bit floats) and `PinsKnownTo` (which of a map's
  Pins one reader knows). Each takes the elements as served, one element's JSON text each: an opened world's through
  the fifth node, `ServedElements`, or the API's, the `Elements` of `ListAllElements` for the four map types appended
  into one list. `UOWLayout`: `LayoutByKind`, `LayoutAround` and `LayoutByLinks3d`, each with its Unplaced reading,
  over the `FOWWorldGraph` that `UOWGraph::Read` answers. Answers are structs (`FOWWorldMapSpace`, `FOWMapLayout`,
  `FOWMapCarry`, `FOWPinsKnownTo`, `FOWLayoutPoint`, `FOWLayoutAroundPoint`, `FOWLayoutByLinks3d` and the rows inside
  them): map pixels stay `int64`, as the core reads them, and layout and carry points are `FVector2D` or `FVector`, in
  doubles, so the points match the core's to the bit. A refusal is `false` and the reason: the core's sentence, by-links-3d's
  word (`held-box`, ...), `no map <id>`, or `elements[n]: ` and where a row's text does not parse. The names are the Unity
  SDK's `OWMapSpace` and `OWLayout` calls', but `OWMapSpace.Of`, which is `MapSpaceOf` here. Held by every case of the
  map-space fixture, the layout fixture, the by-links-3d fixture and the packages' pins-known-to cases, each node's
  answer equal to the core's on the same input. The profile's `down_cases` (`downOf`) are still not read: the core has
  no such call yet.

## [0.7.0] - 2026-11-27

The plugin makes a written promise about what a release may change, checked on every push, and takes the name
the TypeScript SDK keeps in its 5.0 for a type's colour group: `OWPresentation::GroupOf`, with `FamilyOf` and two
layout `version` fields marked to leave in 1.0. Parity with the TypeScript SDK 4.212.3 on too-deep world files and
names a pack refuses, and every pack now refuses a name its own reader refuses. A minor release because it adds
public API (below).

### Added

- **The plugin's written promise, held on every change.** A patch release fixes and a minor release adds; neither
  removes nor renames a public name, and the plugin keeps to this while it is 0.x. A name that will go is marked first,
  saying since which release, what to use instead and the release it leaves in, and goes no sooner than six months
  later, in 1.0. The README's Versions line says so and links the docs' Stability page. The mark is `[[deprecated("Since
  X.Y.Z. Leaves in 1.0. Use Y.")]]` in C++, and `DeprecatedFunction` with that `DeprecationMessage` on a Blueprint node.
  `tools/verify_promise.py` holds the public names of the core's and the plugin's headers, listed in
  `tools/public-names.json`, and their marks to the promise in the tests workflow, with Python's standard library;
  `tools/mutants_promise.py` watches it fail once for each rule. No release so far has removed or renamed a public
  name; the first marks are under Deprecated below.
- **`OWPresentation::GroupOf`, the TypeScript SDK's `groupOf`, the name its 5.0 keeps.** A type's colour group, its
  colour word (`blue`, `green`, `pink` or `amber`), and `""` for a word that is not one of the 22 slugs: the answer
  `FamilyOf` has always given, under the TypeScript SDK's name. The core's own readers (the graph's node `family`,
  the layout's group order) now call it.

### Deprecated

- **`OWPresentation::FamilyOf`, since 0.7.0: use `OWPresentation::GroupOf`. It leaves in 1.0.** It answers through
  `GroupOf`, so the two never differ. The TypeScript SDK's own `familyOf` answers the group's words from before its
  4.102.0 (`agents`, `world`, `abstract`, `temporal`); this one has always answered the colour words, so a move to
  `GroupOf` changes no answer. A graph node's `family` field, `FOWGraphNode::Family` in Blueprint, stays, as the
  TypeScript SDK's `OwGraphNode.family` does.
- **`OWLayoutByKind::version` and `OWLayoutAround::version`, since 0.7.0, with nothing in their place. They leave in
  1.0.** Each is always 1; a method's word, `method`, is its version, and the layout profile's mark carries no
  version key (the TypeScript SDK's two `version` keys, deprecated since its 4.177.0). Read `method`.
  `OWLayoutByLinks3d::version` stays: it moves when the method's answers do, as the TypeScript SDK's
  `BY_LINKS_3D_VERSION`.

A C++ caller of a deprecated name sees the mark's words as a warning (MSVC's C4996, or `-Wdeprecated-declarations`),
never an error.

### Fixed

- **Parity with the TypeScript SDK 4.212.3: `OWWorldArchive::PackWorld` refuses files holding `world.json`,
  `elements/` or `spatial/` only in another case**, as a copy and as a share, and writes nothing; its message begins
  with the cause, `name_case`, and names both spellings, as the readers refuse such a world. Before, it wrote `Spatial/`
  (or `spatial/` with a long s) beside `elements/`, or `Elements/` alone, into a file that its own reader then refused.
  `PackFolder`, `Pack` and Blueprint's `PackWorldFolder` already refused such a folder. `PackFiles` still packs
  exactly the files it is given.
- **Parity with the TypeScript SDK 4.212.3: a world file refused for a `world.json` nested past 200 levels says it in
  words alone.** `OWWorldArchive::Read`'s message, and Blueprint's `FOWArchiveVerdict.Message` with it, is now
  "world.json is nested more than 200 deep", with no `too_deep:` mark and no byte offset; the code is `world_fault`
  (`WorldFault` in Blueprint), which a tool reads. A folder's errors and a skipped file's keep `too_deep` in their text,
  as the TypeScript SDK's folder route and skip reasons do.
- **`PackWorld` and `PackFolder` refuse such a `world.json` in the same words**, as the TypeScript SDK's
  `writeWorldFile` does, where they said it "is not an object with an id".
- **`OWWorldArchive::PackWorld`, and every pack through it, refuses to write a world file its own reader would refuse
  for a name**, as the folder format's writer rules ask (section 4.7: OW-16 to OW-19, OW-22) and as the TypeScript
  SDK's `writeWorldFile` refuses it. Before anything is written, the top folder and every entry name go through the
  reader's checks: an unsafe path (a `..` segment, a backslash, a top folder that is not one plain name, such as
  `a/b`) is refused `unsafe_path`; a name some disk cannot hold (a Windows device name such as `media/aux.png`, a
  name ending in a dot or a space, a reserved or control character), `name`; two names that are one after case
  folding, `collision`; a path that would be a file and a folder, `unsafe_path`, and so is a top folder named
  `mimetype` (the marker's name), while one named `MimeType` is refused `collision`. The message begins with the cause
  and ends "nothing was written". Before, `PackWorld` wrote such files and `OWWorldArchive::Read` then refused them.
  This reaches `PackFolder`, `Pack`, `OWWorld::Pack`, Blueprint's `PackWorldFolder` and `UOWWorld::PackToFile`, whose
  top folder is the archive's file name. The checks are one function, `OWWorldArchive::EntryNamesFault`, which a tool
  can call on its own list of names. `PackFiles` still packs exactly the files it is given.

## [0.6.0] - 2026-11-27

A join preview names the Character a person's invite link offers, and a world file refused for its `world.json`
says what is wrong with it, in C++ and in Blueprints. A minor release because it adds public API (below).

### Added

- **A person's invite link can name the Character its person will play.** `OWJoinPreview::character_name` is that
  Character's name, absent when the link names none, when that Character has since been deleted, hidden or taken (keel
  sends null), and on an agent's or a player's link (where keel sends no such key). Parity with the TypeScript SDK
  4.211.0, its preview read with and without the key.
- **A world file refused for a `world.json` it cannot read says what is wrong with it**: `OWArchiveRead::world_fault`
  is `too_deep` (nested past 200 levels) or `not_json`, the folder read report's words, beside the reason
  `not_a_world`; a tool reads the field, never the message. It is `""` on every other refusal: no `world.json`, one
  that is JSON but no object, one with no id. Blueprint's `FOWArchiveVerdict` (from `Check World File` and
  `Open World File`) carries it as `WorldFault`. Parity with the TypeScript SDK 4.212.0, its test vector ported.

## [0.5.0] - 2026-11-27

A calendar has size bounds, and a date past the exact range of whole numbers is shown as a plain number, as the
calendar profile now says. Pinned to schema-dist serial 149. A minor release because it adds public API and
changes a type (below).

### Added

- **A calendar has size bounds, and a date past the exact range is a plain number** (the calendar profile at
  schema-dist serial 149). A value with more than 256 eras, 64 months, a week longer than 64 steps or with more than 64
  names, more than 16 entries in `intercalary`, an `except` longer than 8, or a template or a name longer than 256 code
  points (counted as decoded, untrimmed, not normalised) is not a calendar, and neither is one whose longest year (the
  months plus every entry in `intercalary`) is longer than 2^53 - 1: `OWCalendar::ReadValue` and `ReadConfig` return
  `std::nullopt`, and its dates print as the bare step. A date whose step, year index plus any leap rule's `offset`, or
  shown year lies outside -(2^53 - 1) to 2^53 - 1 is printed as the plain step by `OWCalendar::FormatStep` and by the
  `FormatStep` Blueprint node, has no weekday, and `OWCalendar::IsPastExactRange` names it. The profile's fixture
  (191 cases, 100 new) is read whole. Tests: `tests/test_calendar.cpp`, `tests/test_calendar_cost.cpp`.

### Changed

- **`OWCalendarBreakdown::abs_year` and `year` are `std::optional<int64_t>`**: absent, with every other field but
  `step` (and `era` -1), for a date past the exact range. C++ that read them as `int64_t` reads `*b.year` or
  `b.year.value_or(…)`. The Blueprint struct `FOWStepBreakdown` keeps `int64` fields: such a date holds only its step,
  every other part 0, `""` or -1, and its new `bPastExactRange` is true, which tells a date with no year from one
  in year 0.
- Schema pin to `v0.34.1-dist.149` (`6792960`); canonical `00.34.01` unchanged. Only the calendar profile and its
  fixture moved; the generated files moved in their stamp only. The shared calendar cost cases are timed on the
  calendar read past the size bounds, since five of them hold templates or names of thousands of characters.

## [0.4.0] - 2026-11-26

An element read over the onlyworlds.com API becomes its Blueprint struct with `<Type>FromJson`, the same struct a
world on disk gives. A file nested more than 200 levels deep is left out by name, `too_deep`, counted in its text
as every OnlyWorlds reader counts it. The name finder passes over web addresses, and over Markdown's code, HTML and
definitions when told the text is Markdown. The plugin names its engine, its platform and its icon, and keeps its
core when Epic's `BuildPlugin` packages it. Pinned to schema-dist serial 148 (the folder format 0.3.25).

### Added

- **The name finder passes over web addresses, and over Markdown's code, HTML and definitions when told the text is
  Markdown.** In any text a bare web address (`http://` or `https://` in any ASCII case, to the next white space or
  `<`) and an autolink (`<scheme:…>`) are passed over. `OWNameFinder::Find(text, true)` also reads nothing inside an
  inline code span, a fenced code block, an HTML tag or comment, or a reference definition's line; `Find(text)` keeps
  a rich-text node's literal backticks as prose. Parity with the TypeScript SDK 4.208.0, its version 3 cases (84, 16
  with the option, 14 timed) vendored byte for byte.
- **The plugin names its engine, its platform and its icon.** `OnlyWorlds.uplugin` carries `EngineVersion` 5.8.0,
  a `PlatformAllowList` of Win64 on its module (the one platform it is built and tested on), a docs and a support
  link, and `Resources/Icon128.png`, for the editor's Plugins window.
- **A plugin packaged with Epic's `BuildPlugin` keeps its core.** `Config/FilterPlugin.ini` lists `Core/`, the plain
  C++ core the module compiles in. Without it the package `BuildPlugin` writes left `Core/` out, though the plugin's
  public headers include it. The release zip on GitHub always carried it.
- **A file nested past 200 is refused by name, `too_deep`** (the folder format's OW-25): the depth of its deepest object
  or array, the file's top value at 1, objects and arrays both counted, so a plain value inside the 200th is read. The
  core's parser draws the line (`OWJson::MaxDepth`, `OWJson::TooDeep`, `OWJsonParseResult::too_deep`); its old line
  was 512. An element file past it is skipped into `errors` as `<path>: too_deep: ...`, its bytes kept in
  `other_files`, as the TypeScript SDK's folder reader skips it; a share leaves it out as unread, and a world.json
  nested that deep is no world. Tests: `tests/test_too_deep.cpp`.

- `UOWElements::<Type>FromJson(Json, <Type>, Reason)`, one pure Blueprint node per element type (`CharacterFromJson`,
  …): an element's JSON text, as the client's read nodes answer it, into the same `FOW<Type>` struct `Find<Type>`
  gives from a world on disk, so a Blueprint on the onlyworlds.com API breaks the same struct. Refused, with the
  reason and an empty struct: text that is not JSON, and JSON that is not an object. Generated with the structs.
  Tests: `OnlyWorlds.Models.FromJson.Doors`, `.World` (every element of Sikelia and Moppetopia, its text through the
  node, equal to `Find<Type>`'s struct), `.Refused`, and `OnlyWorldsLive.Models.CharacterFromJson` (a Moppetopia
  Character read over its public key and broken).

### Changed

- Schema pin to `v0.34.1-dist.148` (`93e7232`): canonical `00.34.01` unchanged; the generated files moved in their
  stamp only. The `.owworld` set gains its nine depth cases (OW-25), now 120 generated fixtures, each with the set's
  verdict and its reader-side `left_out`. The folder format is 0.3.25.

## [0.3.0] - 2026-11-25

A world can be packed as a share, which leaves out what a reader should not get: elements marked hidden and files
the folder reader would not serve (`bAsShare` on the two Blueprint pack nodes). The C++ core says which of a world's
calendars speaks, by the World's `x_calendar`. A new element's file name is the one the other OnlyWorlds SDKs give it,
and a new element whose type is not one of the 22 never gets a path outside `elements/`. Pinned to schema-dist serial
147.

### Added

- A share (the folder format's section 4.8): `OWWorldArchive::PackWorld`, `PackFolder`, `Pack` and `OWWorld::Pack` take
  `include_hidden` (true by default: a copy, as before), and the Blueprint nodes `PackWorldFolder` and
  `UOWWorld::PackToFile` take `bAsShare`. A share leaves out an element marked `hidden` (any value but absent, null and
  false) and every file under `elements/` and `spatial/` the folder reader would not serve as one element (not UTF-8,
  not JSON, no id, not in a type folder, in a deeper folder, or one of two files holding the same id), and names them
  in `OWPacked::hidden_left_out` and, apart, `unread_left_out`. The world-file set's two share cases (OW-23) are a
  test.
- Which calendar speaks for a world (the calendar profile's paragraph of that name): `OWCalendar::SpeakingCalendar(world,
  elements)` in the core reads the World's `x_calendar`, the id of the element whose calendar speaks, matched as
  written. A name that holds no calendar the reader reads gives none, never another in its place; with none named, the
  world's only calendar speaks, and with several, none. The calendar fixture's world cases are checked in
  `tests/test_calendar.cpp`. No Blueprint node for it yet.

### Changed

- Schema pin to `v0.34.1-dist.147` (`9d7fb97`): canonical `00.34.01` unchanged; the generated files moved in their
  stamp only. The calendar fixture gains twelve cases naming which calendar speaks (91 cases, 48 calendars, 256
  steps), answered by `OWCalendar::SpeakingCalendar`; the address fixture gains eleven (230: 109 parse, 83 prose),
  each answered with no change in the core. The `.owworld` set gains its two fold cases, now 111 generated fixtures,
  each with the set's verdict.

### Fixed

- `OWWorld::ToFiles` leaves out a new element whose type is not one of the 22 type slugs, as it already left out one
  whose two file names are both held. Since 0.2.0 `WriteFolder` and `Pack` refuse such an element, but `ToFiles`
  still mapped it to a path built from its type (`elements/../escape/…` for the type `../escape`), so a caller that
  wrote the map itself, or handed it to `OWWorldArchive::PackFiles`, could write outside `elements/`. Nor does such an
  element take a name from a typed sibling.
- A new element's file name drops only the combining diacritics (U+0300 to U+036F) from its name, as the TypeScript
  and Python packages do (the folder format's section 3.2). It dropped every nonspacing mark, so `a`, U+064E, `b`
  gave `ab--….json` where the packages give `a-b--….json`. An element read from a file keeps the name it was read
  from. The shared file-name set (38 names and their slugs, `tests/data/file-names.fixture.json`, held by its
  sha256) is now a test.

## [0.2.0] - 2026-11-25

A world file now leaves out who wrote each element unless asked. A world folder's fixed names (`world.json`,
`elements/`, `spatial/`) are read as written, and one held only in another case is refused with the name to fix.
An element's declared type counts only when it is one of the 22 type slugs exactly, and a new element whose type is
not one is refused, which closes a write outside `elements/`. Three readers follow the other OnlyWorlds SDKs in the
C++ core (not yet Blueprint nodes): element names found in prose, which of a map's Pins one reader knows, and the
most linked elements of each type. The README's Blueprint first run is built and run by a test. Pinned to
schema-dist serial 146. `OWWorldArchive::Reasons` gains a cause, so a game module built against 0.1.0 rebuilds.

### Changed

- Schema pin to `v0.34.1-dist.146` (`7f29ae4`): canonical `00.34.01` unchanged; the generated files moved in their
  stamp only. The address fixture gains one prose case (219 in all) and the calendar fixture one calendar (79 cases,
  36 calendars), each answered with no change, in the core and in the plugin. The `.owworld` set's new cases (a fixed
  name held only in another case, `spatial/`'s four types, a dot-folder inside a world, what a share may carry) each
  get the set's verdict, now 109 generated fixtures.
- **`world.json`, `elements/` and `spatial/` are read as written, and one held in another case is refused, never
  read as an empty world** (folder spec 4.8, ruled 2026-11-25). A folder holding `Elements/`, `World.JSON` or
  `Spatial/` and not the name itself gives `nullptr` from `OWWorld::ReadFolder`, as for no world.json, and
  `OWWorld::FolderFault(path)` says why (the cause `name_case` and both spellings). Before, on Windows and macOS the
  folder was read as if the name were right, and on Linux it read with no elements: one folder, two worlds. Every
  other door asks the same question of a listing, never of the file system: `OWWorld::FromFiles` (`nullptr` the same
  way; `OWWorld::FixedNameFault` over the first segments says why), `OWWorldArchive::Read` (cause `name_case`:
  a world file holding `abbey/Elements/` alone was accepted as empty, and `abbey/World.JSON` refused as
  `not_a_world`), `PackFolder` and `Pack` (on Windows they wrote `Elements/` into the archive as `elements/`; now not
  ok, the message naming the cause), and `OWWorld::WriteFolder` (false, nothing written: on Windows the files landed
  inside `Elements/`, where no reader looks). Names are compared by `OWUnicode::Fold` (OW-18's NFC and simple case
  folding), so `ſpatial/` is `spatial/` in another case; a folder that holds both spellings (only a case-sensitive
  disk can) reads the name as written. **`OWWorldArchive::Reasons` has 13 causes** (it was `[12]`; the twelfth is
  followed by `name_case`): a change to an exported symbol, so a game module built against the old header rebuilds.
  The core's runner reads a draft conformance set when `OW_OWWORLD_FIXTURES` names it, and counts the set from its
  `verdicts.json` (no fixed number). On Blueprints, `OpenWorldFolder`'s `Error` names the cause and both spellings for
  such a folder (it said "no world.json" for every refusal), and `OpenWorldFile`'s verdict carries `name_case` as its
  `Reason`.
- **A body's `type` counts only when it is one of the 22 type slugs, exactly** (folder spec 4.1, ruled 2026-11-22).
  `OWElement::Type()` served any non-empty string in the body's `type`: a file in `elements/character/` saying
  `"type": "Location"` was served as a `Location`, and `OfType` looked for it under that word. Now anything but one of
  the 22 as written (another case, a space around it, an unknown word, a plural) declares nothing, and the folder's type
  is served (a number, a list or `null` already did). One of the 22 still wins over the folder, under `spatial/` too
  (any of the 22 there, not only the four the layout held). The body keeps what it says. The cases are the Python
  package's and the TypeScript SDK's shared `declared-type.cases.json` (21), vendored as
  `tests/data/declared-type.cases.json` with its sha256 held, at both doors (`ReadFolder`, `FromFiles`).
- **Under the legacy `spatial/` only `map`, `pin`, `zone` and `marker` are read** (folder spec 4.8, ruled
  2026-11-25). Before, a folder under `spatial/` named by any of the 22 type words was read, so
  `spatial/character/c.json` was served as a Character. Now such a folder is no type folder there: it is named once in
  `OWWorld::errors` (with the four) and its files are kept as bytes in `other_files`, so a write or a pack still
  carries them, at both doors (`ReadFolder`, `FromFiles`, so an `.owworld` too). `spatial/Pin/` was already no type
  folder; its line now names the four. The pack still leaves the author fields out of such a file, as the ruling asks
  of every file under `spatial/`. The fixture set's `pass-OW-24-spatial-untyped` and `-type-case` serve nothing from
  `spatial/` (`tests/test_spatial_four.cpp`, which reads them where the set holds them).
- **A pack leaves out who wrote each element.** `OWWorldArchive::PackWorld`, and so `PackFolder`, `Pack`,
  `OWWorld::Pack` and the two Blueprint nodes (`PackWorldFolder`, `UOWWorld::PackToFile`), now remove the five author
  fields (`created_by`, `changed_by`, `changed_via`, `changed_client`, `doors`: which member and which tool wrote an
  element, a membership id and a door, nothing to someone the world is handed to) from every file under `elements/`
  and the legacy `spatial/` that is one JSON object, whatever its name, extension or depth: a `.owworld` is a file
  handed on (folder spec 4.2). Only top-level keys go (an `x_` value that holds one of the names stays), and a key
  present with `null` goes too. Such a file is written in section 5's form (`OWJson::ToBytes`); a file holding none
  of the five, a file that is no JSON object (an array, a write cut short, not UTF-8), and `world.json`, `media/` and
  `records/` keep their bytes. A trailing `include_author_fields` (on `PackWorld`, `PackFolder`, `Pack` and
  `OWWorld::Pack`, and an Include Author Fields input on both nodes, off by default) carries them, for a byte copy of
  your own folder; `OWPacked::author_fields_left_out` lists the files
  rewritten, and `OWWorldArchive::StripAuthorFields(files)` and `WithoutAuthorFields(bytes, out)` do the same to a
  file map or one file (`OW_API`). `PackFiles` is unchanged: it writes what it is handed (OW-9). Parity with the TypeScript SDK 4.203.2 (and
  4.109.0): `tests/data/author-fields.fixture.json` (8 cases, the same bytes as the TypeScript SDK's and the Python
  package's) is vendored byte for byte with its sha256 held, and every case passes through every door, each entry
  compared byte for byte, with the count.

  "One JSON object" is read as the TypeScript SDK reads a file it did not write: the core's strict parser (UTF-8, a
  byte order mark read past, RFC 8259, one value and nothing after it), at most 200 deep (the parser itself reads to
  512), every number one a double holds. **Where the core would write a number other than JavaScript does, a file
  keeps its bytes, which is the safe side for every reader:** the core keeps an integer as written, so a file holding
  an integer past 2^53 that JavaScript reads rounded (`12345678901234567891`, `9007199254740993`) keeps its
  bytes, as in the TypeScript SDK since 4.203.2, the author fields included, as a number no double holds (`1e400`), which
  the core reads and would write back as read, does in both. A lone surrogate's escape is kept and written back
  escaped, as the TypeScript SDK writes it. An integer-like key (`"0"`, `"12"`) keeps its place in the object, where
  `JSON.stringify` would put it first. On Sikelia (20,913 element files, every one holding an author field) all
  20,913 are rewritten and none kept; the pack takes about half a second.
- README, the Blueprint first run: its steps now say what the graph needs that they left out. The Blueprint is the
  Level Blueprint or an Actor Blueprint placed in the level, and the For Each Loop is entered from Open World Folder's
  exec output (without that link the loop never runs). The Output Log's form of the names, and of the reason when the
  folder is missing, is given. The note that the steps had never been run is replaced by what runs them now.
- `OWWorld` reads names as written, as the folder format rules (2026-11-23), at both doors (`ReadFolder` and
  `FromFiles`, so an `.owworld` too). A type folder is one of the 22 type words in lower case: `elements/Character/`,
  and any other folder under `elements/` or `spatial/` that is not a type (`elements/vessel/`), was read as a type of
  that name and is now not read, its files kept as bytes in `other_files` and the folder named in `errors`
  (`elements/Character/: not a type folder ...`). An element file's extension is `.json` in lower case: `X.JSON` was
  already not read, and is now named in `errors` too, so a reader on any file system says the same. Ids are compared
  as written, as before and now held by a test: one UUID in capitals in one file and in lower case in another is two
  elements, and so is one without hyphens, in braces or with a space before it. A world read and written back by this
  package reads as before, and so does a new element added with a type word in lower case (`Add("character", ...)`);
  one added as `Add("Character", ...)` is written to a folder no reader reads. The plugin's `UOWWorld` reads through
  the core and follows it; `GetErrors` lists the new lines.

### Added

- The README's Blueprint first run ("On Blueprints, from a world on disk") built in code and run. The host's editor
  module builds its graph node for node as an Actor Blueprint (`OWFirstRunGraph.cpp`: Event BeginPlay, Open World
  Folder, Get All Characters, For Each Loop, Break OWCharacter, Print String of Name; each node placed as the editor
  places one, each link made through the K2 schema). `-run=OWMakeFirstRun` saves it as `/Game/OW/BP_OWFirstRun` with
  Path `Worlds/hyperion`; `-Play` runs it after the save and `-PlayOnly` runs the saved asset, each placing it in a
  game world and dispatching its BeginPlay, so Print String's lines land in the log. The automation test
  `OnlyWorlds.FirstRun.Blueprint` holds it: on the example world the repository carries, the three Characters' names
  in order (Mr. Steinway, Rachmaninov, The Consul); on a folder that is not there, nothing printed and the plugin's
  `no world.json in <path>`.
- Element names found in prose: `OWNameFinder`, in the C++ core, not yet a Blueprint node. Parity with the TypeScript
  SDK 4.198.0 (`nameFinder`) and the Python package (`name_finder`), held to their shared cases,
  `tests/data/name-finder.cases.json` (version 2, the same bytes, its sha256 held by the test): every case and its
  shared names, and the ten timed recipes each within the file's 2 seconds. `OWNameFinder::Of(elements, case)` reads
  a JSON list's names once (each element's `name`, or the names a function gives) under `OWNameCase::Exact` or
  `OWNameCase::Folded`, with no default; `Find(text)` lists every whole name in order, none overlapping, with its
  `start` and `end` in UTF-8 bytes (as `OWAddress::FindAll` counts) and the element's place in the list. A name is
  whole when no letter, combining mark, decimal digit or underscore of any script is beside it; it is trimmed of white
  space and three characters at least; the longest whole name wins where several start; a name two elements share is
  never answered and is listed in `Shared()`; nothing is read inside an address or a Markdown link. The text is read
  once from its end, so the cost grows with the text alone, however many names. `OWUnicode` gains
  `IsDecimalDigit` (general category Nd, generated from the same Unicode 15.1.0 file as the letters and marks) and
  `SimpleFold` (one code point's simple case folding).
- Which of a map's Pins one reader knows: `OWMapSpace::PinsKnownTo(pins, served)`, in the C++ core, not yet a
  Blueprint node. Parity with the TypeScript SDK 4.200.0 (`pinsKnownTo`) and the Python package (`pins_known_to`),
  held to their shared cases, `tests/data/pins-known-to.cases.json` (version 1, the same bytes, its sha256 held by
  the test): all 31 cases, whole and in key order, and all 8 refusals. A Pin is known when the element it places is
  among the elements that reader was served, `whole` or `known_of` (a stub); the Pins whose element was not served
  are a count, never ids, and a Pin that places nothing is counted apart. It reads nothing else, so a map drawn as one
  Character sees it cannot show more than the world told that reader.
- The most linked elements of each type: `OWLanding::MostLinkedOf(graph, options)`, in the C++ core, not yet a
  Blueprint node. Parity with the TypeScript SDK 4.203.0 (`mostLinkedOf`) and the Python package (`most_linked_of`),
  held to their shared fixture, `tests/data/most-linked.fixture.json` (the same bytes, its sha256 held by the test):
  all 18 cases, whole and in key order. Over the graph `OWGraph::WorldGraph` answered for a reader, for each type its
  most linked nodes by `OWGraph::DegreeOf`, highest first, ties by id in code point order, at most `per_type` (3) of
  each: a few of every type, never one ranking. A node of degree 0 and a known-of node are never picked.
  `OWMostLinked::ToJson()` is `{per_type, by_type}`; an unknown option, or a `per_type` that is not a whole number
  from 1 to 2^53 - 1, is refused by name.
- The calendar's cost cases: a stored calendar does not set what one date label costs. Parity with the TypeScript SDK
  4.201.2, its cost cases replayed (`tests/data/calendar-cost.cases.json`, the same bytes as the TypeScript SDK's and
  the Python package's, its sha256 held by the test): a long run of white space in a template or a month name, 20,000
  commas at a label's edge and a month of 5,000,000 days, each label in its words and inside the file's 50 ms line.
  The core already filled and closed up a label in one pass and found a day by walking the months, so nothing in it
  changed; the roundtrip case's read back is the TypeScript SDK's `parseDate`, which the core does not have, so its
  label alone is held.

### Fixed

- **A new element whose type is not one of the 22 type slugs, exactly, is refused, and so can no longer be written
  outside `elements/`.** `OWWorld::Add(type, body)` took any type, and the file went to `elements/<type>/`:
  `"Character"` or `"widget"` wrote a folder no reader reads, `""` wrote the file loose in `elements/`, and a type
  such as `"../escape"` wrote it beside `elements/`, `"../../x"` outside the world folder. Now `WriteRefusal` names the
  cause and the 22, so `WriteFolder` returns false with nothing written and `Pack` is not ok with the same words, as
  the TypeScript SDK's and the Python package's folder writers refuse an unknown type (after a `ToFiles` too).
  `ToFiles` itself still lists such a path; a caller writing its map by hand asks `WriteRefusal` first.

- **A write into a type folder spelled in another case is refused.** `OWWorld::WriteFolder` put a new Character into
  `elements/character/`, which on Windows and macOS is the folder's `elements/Character/`, where no reader reads it (a
  type folder is read as written, folder spec 4.8, ruled 2026-11-23). It now returns false and writes nothing when a
  file would go into a type folder (under `elements/` or `spatial/`) that the target folder, or the write's own files,
  hold in another spelling; the error names both folders (`OWWorld::TypeFolderFault`). A folder that already holds
  both spellings (only a case-sensitive disk can) is written as each is spelled, and another type's folder in another
  case does not stop the write.
- **A tool's `world.json` under a dot-folder inside the world no longer refuses a world file** (folder spec 4.7,
  OW-5, ruled 2026-11-24). `OWWorldArchive::Read` refused `abbey/.atlas/world.json` as a second world
  (`more_than_one`); a dot-folder is never a world, wherever it sits (`..atlas/`, `elements/character/.trash/` too), so
  the second-world check no longer looks under one, as the folder reader never reads one. Every other check still
  reads those entries. The fixture set's `pass-OW-5-dot-folder-inside` passes (`tests/test_dot_folder_world.cpp`).
- **`OWAddress::FindAll` reads a prefix that holds no address once.** `ReadAt` parsed the text at every length of
  the path after a prefix, building a reading each time, so a text full of bare prefixes paid a whole `Parse` a
  character: 60,000 `ow://character/` took 239 to 293 ms in the core's test build (`build.cmd`, MSVC `/O2`), 17 to 20
  times the TypeScript SDK's 14 ms on Node, and `OWNameFinder::Find` paid the same on such a text. Now an end is
  parsed only when its last 36 characters are an id and the word before it is one of the 22 as written, as the
  TypeScript SDK's `readOwLinkAt` does, and a moment only when it reads as a step: the same text takes about 3 ms.
  Every answer is the same: the address fixture's cases, and 30,000 made texts read by the old and the new finder
  (`FindAll` on each, `ReadAt` at every byte of 3,000). A timed test holds both the recipe and 10,000 bare prefixes
  of both forms (`tests/test_address.cpp`). The plugin's `UOWAddresses::FindAddresses` and `ReadAddressAt` call the core
  and follow it.

## [0.1.0] - 2026-11-23

The first numbered release: the plugin as built so far, every call as [docs/reference.md](docs/reference.md) describes
it, in one zip.

### Added

- `EOWLensRung::CoBuilder`, the fifth rung the core reads (`co-builder`): a keeper beside the owner, who reads the whole
  world but what is proposed, hidden elements included and marked, with none of the owner's two counts. Last in the
  enum, so no earlier rung's value moves. `UOWLens`, `UOWGraph` and `UOWCharter` take it as every other rung.

- `BulkWrite` gains `bCreateOnly` (off by default), the core's `OWBulkOptions::create_only`: sent as `create_only`, every
  item with an id is created and never replaced; an id the world already holds answers that item's slot 409, its
  `Error.Code` `id_conflict`, and the rest of the batch goes on. Off, the body is the one sent before.

- The release zip, `onlyworlds-unreal-<version>.zip`: one `OnlyWorlds/` folder to drop into a project's `Plugins/`,
  `Plugin/OnlyWorlds/` as the tagged commit holds it, with a copy of the licence inside. It leaves out the automation
  tests (`Source/OnlyWorlds/Private/Tests/`): they need the repository's fixtures and run from a clone.
  `tools/release_zip.py <tag>` makes it from git, never from the working folder (so never a build's `Binaries/` or
  `Intermediate/`), refuses a tag that the `.uplugin`'s `VersionName` does not match, and writes the same bytes for the
  same commit; the tests workflow makes it on every push.

- A front door for a first-time reader: `LICENSE` (MIT), `SECURITY.md`, a README with an install and a first run on
  the public sample world Moppetopia with its demo key (`Host/Source/OWHost/OWFirstRun.cpp`, the console command
  `OnlyWorlds.FirstRun`), the full reference moved to `docs/reference.md`, and two workflows on every push and pull
  request (the commit messages' words; the drift checks and the core's suite built with MSVC on Windows, against zlib
  1.3 built from its release). `build.cmd` takes zlib's folder and library from `ZLIB` and `ZLIB_LIB` when set.

- Joining a world by invite link, in the core (`OWJoin.h`): `OWJoin::ParseLink(text)` reads the `ow_j_` code out of a
  pasted link or a bare code (`""` when the text holds none; trimmed of Unicode's White_Space, read after the last
  `#`, no white space inside, text that is not UTF-8 none). `OWJoin::Preview(code, where, done)` (POST `/join/preview/`)
  and `OWJoin::Redeem(code, options, where, done)` (POST `/join/`) send no credential, only `{code}` and the
  `OWRedeemOptions` set (`name`, `agent_name`, `character`, in that order) with `Content-Type`, through the
  `OWJoinConfig`'s transport and `base_url` (production's by default, `""` too). They answer an `OWJoinPreview` (the
  reader, the world without its id, the inviter, the role, a person link's note, the glimpse as an `OWJoinGlimpse` of
  things and links with `ToJson()`, and a table's `max_uses`, `uses_left`, `name_required` and `OWJoinPick`s, with
  `IsTable()`) and an `OWJoined` (a player's read key and Character, or an agent's seat key, secret, seat, base URL,
  `.env` lines, its `front_door` as served and its `reading_aids` as `OWCharter::Served` reads them; `RoleInWorld()`;
  `served` the answer whole). `OWClient::AcceptJoin(code, done)` (POST `/account/join/`) accepts a person's link on an
  account token, the Bearer alone, answering an `OWJoinedMembership`. `OWJoin::PreviewOf`, `JoinedOf` and
  `MembershipOf` read a kept answer. `OWApiError` tells keel's join refusals apart: `IsCharacterTaken`,
  `IsCharacterInvalid`, `IsWorldFull`, `IsAlreadyMember`, `IsPinRequired`. Refused with nothing sent: an empty code
  (all three), no transport, and `AcceptJoin` on any key but an `ow_a_` token. All three requests are made by the
  client's one request builder (`OWClient.cpp`), so the path-segment scan reads them. The wire test records the three
  routes and holds each join model to keel's document, the preview both ways. Parity with the Unity SDK's `OWJoin`
  and `AcceptJoinAsync`, the Godot SDK's `OWJoin` and `accept_join`, and the TypeScript SDK's `previewJoin`,
  `redeemJoin` and `acceptJoin`. Not on Blueprints yet.
- The map-space profile's frame reading (rules 13 and 14, serial 139), in the core: `OWMapSpace::CarryOf(map, x, y,
  maps)` answers an `OWMapCarry`, `{parent_frame, lint, points, stop}`: where a point on a child Map lies on its
  parent, by the child's `x_parent_frame` (`[x0, y0, x1, y1]` in the parent's pixels), and on each Map above it, one
  level at a time, as `x0 + ((x * (x1 - x0)) / width)` and its y in 64-bit floats in that order. The Map's own frame
  and lint (`no_parent`, `not_four_numbers`, `not_a_box`), the points carried, and why the walk stopped (`top`,
  `dangling`, `cycle`, `no_frame`, `no_carry`); `OWMapSpace::CarryStops()` and `CarryLints()` name the words, and
  `OWMapSpace::NumberOf` reads a number as the rule does (a finite double, the nearest to its text; one past a
  double's range none). A carry size is any whole double above 0, with no bound at 2^53, as npm's `carryOf` reads it,
  where `WholeOf` (the map-space reading's) stops at 2^53. A caller's mistake is named in `error`, nothing read. Parity
  with the TypeScript SDK 4.183.0 (`carryOf`). Every one of the fixture's `frame_cases` (66 at this pin) passes, each
  number compared exactly as a double; the fixture's 115 numbers with a fraction or an exponent are first held to
  the bits Python reads (`tests/data/map-space-frames.bits.json`, written by the new
  `codegen/generate_frame_bits.py`, `--check` its drift guard), and the core's reader reads every one exactly. The
  `down_cases` (`downOf`) are still read by no test. No Blueprint layer.
- The profiles' fold and order under public names, in the core: the new `OWText.h`, `OWText::TrimAndFold(text)` (a
  text trimmed of Unicode's White_Space at both ends, nothing inside touched, then simple case folding by Unicode
  15.1's C and S rows, with no normalization first: a byte order mark, a zero width space and U+001C to U+001F stay,
  the long s folds to s, the sharp s stays) and `OWText::CompareByCodePoint(a, b)` (negative, 0 or positive as `a`
  sorts before, with or after `b` by code point, never by UTF-16 unit or a collation), with `OWText::ByCodePoint`, the
  same order for `std::sort`, `std::map` and `std::set`. Every profile reader here already matched and ordered by
  them: `TrimAndFold` is `OWMessage::Fold` under the profiles' name (both stay; `OWUnicode::Fold` is OW-18's, NFC
  first, and is another fold), and the map-space reader's file-local order is now `OWText::ByCodePoint`. Parity with
  the TypeScript SDK 4.180.0 (`trimAndFold`, `byCodePoint`): its test file ported case for case
  (`tests/test_text.cpp`), but its refusal of a value that is not a string, which a `std::string_view` cannot be. No
  Blueprint layer.
- `OWApiError::FieldsRefusal()`, in the core: on a 422 whose `param` is `fields` (a `List` or a `Get` whose `fields`
  list named fields its type does not have), the three keys keel sends inside the envelope's `error` object, typed as
  an `OWFieldsRefusal`: `unknown_fields` (every unknown name, in the order sent), `types_with_field` (for each unknown
  name another type has, those types, in the order served; `TypesWith(name)` looks one up) and `allowed_fields` (the
  names the type takes). Absent on any other error, when keel sends no `unknown_fields` list, when the keys are not
  inside `error`, or when the body is not JSON; an entry that is not a string, or a `types_with_field` entry that is
  not a list, is left out, and a key keel left out reads empty. Parity with the TypeScript SDK 4.179.0
  (`fieldsRefusal`), its three tests ported. Core only: the Blueprint `FOWApiError` carries `Param` and `RawBody`,
  not the three lists yet.
- `OWBulkOptions::create_only`, in the core: `Bulk` with it true sends `create_only`, and every item with an id is
  created as `Create` creates it, never replaced. An id the world already holds answers that item's slot 409
  `id_conflict`, and the element stays as it was; the rest of the batch goes on as before, and the slot reads as any
  failed slot does (`OWBulkResult::Failed`, its error's `IsIdConflict`). False (the default), the body is the one
  earlier versions sent. Parity with the TypeScript SDK 4.185.0, its test vector ported (its refusal of a value that is
  not a boolean has no counterpart here: the member is a `bool`). Core only: the Blueprint node `BulkWrite` takes
  `atomic` and a key, not this option yet.
- The third default layout, `by-links-3d` (the default layouts page, serial 137), in the core:
  `OWLayout::LayoutByLinks3d(graph, elements, held, heldUnit)` lays a whole graph out in three dimensions by its links.
  The body of the graph is cut into groups round its most linked elements, packed apart in directions read from a
  table (`OWLayoutDirections.generated.cpp`, written by the new `codegen/generate_layout_3d.py` from the pinned dist's
  table, never computed), and settled by 300 seeded force steps; what hangs off the body fans out from it. The world's
  Map that holds the most of the graph's elements by a Pin, three or more, is a flat plate they stand on, and a Map of a
  place on it a small plate above; a saved layout Map is never the plate. Every other piece of linked elements is laid
  out on its own, round its pinned or held elements or on a ring beside the main shape; an element linked to no other
  and pinned on no map is not placed and is listed in `unplaced`. `held` and `heldUnit` hand back points an earlier
  answer gave, so those elements stand where they stood. The answer, `OWLayoutByLinks3d` (`method` `by-links-3d`,
  `version` 2, `points` with `how`, `group`, `part` and `held`, `centres`, `unplaced`), or a refusal by the page's
  code (`held-not-object`, `held-not-point`, `held-unit`, `held-box`). Every case of the method's fixture (116) passes:
  each point to the last bit, save those the page places with a cosine, a sine or an arcsine, within its 6e-8. No
  Blueprint layer.
- What a saved layout Map does not place (the default layouts page's `unplaced`), in the core:
  `OWLayout::UnplacedByKind`, `UnplacedAround` and `UnplacedByLinks3d` answer the ids of the nodes each method's reading
  counts that are not in `placed` (the element ids of the Map's Pins), by id in code point order; a member of `placed`
  that is not a non-empty string names no element. Every case of both fixtures' `unplaced` suites passes (17 and 9).
- A co-builder, and a contributor's own hidden creations (the lens profile, serial 138), in the core: the hidden mark
  keeps an element from every reader but a keeper (the owner or a co-builder) and the one who made it. A reader's
  `rung` may be `co-builder`, which reads the whole world as the owner does, hidden elements included and bodies as
  stored, with none of the owner's two counts. A contributor reader's `whole` lists the hidden elements it made: each
  is in its view and its body carries `hidden: true`. `OWLens::Resolve`, `OWGraph::WorldGraph`, `OWCharter::CharterOf`
  and `DesignPartsOf` and `OWStrand` read both through the view. The Blueprint layer's `EOWLensRung` and `FOWLensReader` do not carry either
  yet.
- A talk on an Object or a Construct (the room and report profiles, serial 135), in the core:
  `OWLens::TalksOf(element)` answers each `{type, id}` (`OWLens::OWTalk`) a line in the room (the pair `narrative` +
  `Message` and the mark) names in its `objects` (`object`) or `constructs` (`construct`), read from the line alone,
  and `OWReport::TalksOf(element)` the same of a report (the pair `narrative` + `Report` and the mark), the talks a
  reader shows it with, never which one it closed. An entry that is not a string or is empty once trimmed of
  White_Space names nothing, a field that is not a list names none, and every other entry is an id read as written;
  anything that is no line, or no report, answers none. `OWLens::TalkFields` names the two fields. Every case of the
  room fixture's `talk_cases` (13) and the report fixture's (6) passes, each list's count held. No Blueprint layer.
- The design state (the charter profile, serial 135), in the core: `OWCharter::DesignPartsOf(world, reader)` answers
  each Object or Construct the reader is served whole whose subtype, trimmed and folded, is `in design` or `locked`
  (`OWCharter::DesignStates`), as `OWDesignPart {type, id, state}`, only in a world where `CharterOf` finds a Charter
  for that reader: a known-of stub has none, and a reader the hidden mark keeps the Charter from reads none. Every
  case of the charter fixture's `design_cases` (13) passes, the count held. No Blueprint layer.
- A line of a report's `consequences`, read as every reader reads it (the report profile's rule 10, schema-dist serial
  129), in the core: `OWReport::ReadLine(line, world)` and `OWReport::ReadLines(text, world)`, the TypeScript SDK's
  `readReportLine` and `readReportLines` (4.169.0) and the Python package's twins. `ReadLines` splits a text at every
  carriage return and line feed, trims each piece of White_Space (`OWMessage::Trim`) and drops the empty ones.
  `ReadLine` answers an `OWReportLine`: `line`, `address` (the element it names, `ow://<type>/<id>` with the id in
  lowercase, or absent), `reading`, `start` and `end` (the address as written, UTF-8 byte offsets) and `words` (what a
  reader shows). The line's address is the last one `OWAddress::FindAll` finds that names an element of this world; an
  address of another world, a slug, a world alone or a lens with no element stays prose. The address leaves the words
  only when it is canonical, has no moment and no lens, and stands apart, alone or in a matched pair, and a colon
  before it goes too; otherwise the whole line is shown, still naming its element. The page's lines fixture (101 cases
  and 16 texts) runs whole in `tests/test_report_lines.cpp`, read from the vendored folder. Not yet for Blueprints.
- The default layout method, in the core: `OWLayout::LayoutByKind(graph)` and `OWLayout::LayoutAround(graph, focus,
  steps = 1)`, a world's default picture and one element's, the TypeScript SDK's `layoutByKind` and `layoutAround`
  (4.167.0) and the Python package's `layout_by_kind` and `layout_around` (0.127.0). By kind: each kind of element gets
  a point on a circle, links act as springs and neighbours push apart for a fixed number of seeded steps, and the
  answer is fitted into a frame of -1 to 1. Around: the focus at 0, 0, its neighbours on rings round it, and with
  `steps` 2 their neighbours fanned out beyond. Each takes an `OWWorldGraph` or an `OWJsonValue` `{nodes, edges}`, puts
  it in one order first, and answers `OWLayoutByKind` or `OWLayoutAround` (`method`, `version` 1, `points` in the order
  the nodes were handed in, or an `error` naming what it cannot read). By kind gives the TypeScript SDK's points to
  the last bit, around within 1e-12. The kinds' anchors are a table of bit patterns
  (`OWLayoutAnchors.generated.cpp`, written by the new `codegen/generate_layout.py` from the shared fixture), never
  computed. The fixture (`tests/data/by-kind.json`, the TypeScript SDK's bytes) runs whole in `tests/test_layout.cpp`:
  12 by-kind cases bit for bit, 7 around cases. `tools/twin_run.cpp` answers the layout twin's two kinds as well: on
  1,500 random graphs against the TypeScript SDK, 159,081 by-kind points equal to the bit and 705 around runs within
  1e-12. Not yet for Blueprints.

- `OWLanding::LandingOf(graph, options)` in the core (`OWLanding.h`): the landing profile's reader (schema-dist
  `profiles/landing.md`, serial 103), a world's first picture at a door, read from the graph `OWGraph::WorldGraph`
  answers for the visitor, so it sees exactly what that reader may see. The answer (`OWWorldLanding`, `ToJson()` the
  profile's `{mode, size, clusters, unclustered, gaps}`): the most-linked Characters as heads, each with the nodes
  within `hops` steps of it (the nearest head wins, a tie going to the higher-ranked one), every node no head reaches,
  and the gaps (an orphan, a near-orphan, a Character with no place, a Location nobody is in), with the mode (`gaps`
  under `size` nodes, `graph` at it). Options (`OWLandingOptions`, or as JSON the way the packages take them): `heads`
  (5), `hops` (1), `size` (24), each a whole number of 1 or more; an unknown key or another value is refused by name.
  Counted in integers, ids in code point order. Parity with the TypeScript SDK's `landingOf` and the Python package's
  `landing_of`; held to the profile's 30-case fixture by its sha256. Not yet in the plugin's Blueprint library.
- `OWRecord::RecordsOf(character, elements)` in the core (`OWRecord.h`): the record profile's reader (schema-dist
  `profiles/record.md`, serial 102), a Character's records in a world, each a game's run kept as an Event marked by
  `x_record`, read over the elements as served: the run's tool, `played_at`, version, seed and outcome, the
  Character's seat, and their stories of it (`protagonist`, `narrator` or `both`), newest first (`OWCharacterRecord`,
  `ToJson()` the profile's entry). Who took part is the Event's `characters` alone, never `seats`; a run or story still
  proposed is not read; a mark on anything but an Event is no record. Beside it `OWRecord::MarkOf(element)` (the mark
  read, or none for a broken writer: a tool or outcome out of form, a seed or version that is not a string, seats that
  are not an object of strings) and `OWRecord::InstantOf(played_at)`: `played_at` is checked by its parts on the
  Gregorian calendar, never by a date parser, and ordered as an instant to the millisecond, a fraction truncated past
  three digits; ties and stories by id in code point order. Held to the profile's 32-case fixture by its sha256. Not
  yet in the plugin's Blueprint library.
- `OWClient` in the core (`OWClient.h`): the first API client, so a game reads an onlyworlds.com world over keel's v2
  API. The read calls: `Health`, `GetWorld`, `Me` (`OWCharter::Served` reads its `reading_aids`), `Members` (the rows
  `OWMessage` takes), `List` with its typed options and single-link filters, `ListAll` (every page by `has_more`; a
  page that hands back the cursor it was sent stops the walk), `Get`, `Changes` and `ChangesHead` (the tip read,
  conditional on its ETag: a 304 hands back the last 200's tip). Elements are answered as their bodies (`OWJsonValue`),
  errors as one `OWApiError` (keel's envelope, `Retry-After`, the read helpers). The credential rules are the Unity
  SDK's: the PIN only on `GET /me` among the reads and on every request of a legacy key, an account token as a Bearer
  with `world=`, no key reading a public world, and what a client may not send refused before sending. Every value a
  call puts in a request path, the element type and the id, is sent as one escaped segment, as the TypeScript SDK
  sends it since 4.122.1: a string like `abc/hidden` never asks a different route. Requests go
  through `OWTransport` (`OWTransport.h`), one call answered once through a callback, so Unreal's asynchronous HTTP and
  a synchronous test fake both fit; a client may be destroyed with a request in flight. Held to keel's OpenAPI
  document, vendored from the Unity SDK (`tests/data/keel-wire.json`), which follows keel's (at `a42c3fa5ed09`: the Pin
  list takes `element`, the Pins that place that element of any type, `""` for the Pins placing nothing; a read-only
  sign-in's token answers carry `scope`; the AI lens answer carries `charged`; the member rows carry `follows_sponsor`
  and `may_change_character_note`, and two 422 codes, `seat_above_sponsor` and `seat_follows_sponsor`, are listed; the agent seat rows carry `may_change_character`, its note and `follows_sponsor`; the front door on `GET /me`, `POST /join` and two `PUT /me/...` answers serves
  `front_door.charter_element` and `front_door.charter_skill_elements`; a member's PATCH body and answer carry
  `may_change_character`; the draught's answer carries `work[].by_role`; the request body of `POST /account/worlds/{world_id}/messages`
  takes `constructs`, `objects` and `relations` beside `characters`; `POST /bulk` takes `create_only`, and every
  proposal answer declares `house`; both invite link bodies take `note`, and `POST /join/preview` answers it and its `glimpse`); `List` already sends any
  field-named filter as given, so `filter["element"] = id` needs no change here, and no path, method, parameter or
  request key moved.
- `FOWHttpTransport` in the plugin (`OWHttpTransport.h`): the client's transport on Unreal's `FHttpModule`. It
  answers each request once, on the game thread, with the body's bytes as received, or with status 0 and a failure
  (no connection, the timeout, a request that would not start). Unreal's HTTP follows a redirect itself, and nothing
  above it can stop that, so a followed answer is refused as a failure: the client never reads another address's
  answer as keel's. Its automation tests: `OnlyWorlds.Client.Transport.NoConnection` (no network), and
  `OnlyWorldsLive.Client.Health`, `.Moppetopia` and `.Redirect` against production, run by name. Not yet: Blueprint
  calls for the client.
- `OWCharter::Served(answer)` in the core (`OWCharter.h`): the front door's packet as the server serves it,
  `reading_aids` in a `GET /me` answer or an agent's join answer, read as served for that key and never recomputed:
  the Charter, the Guide and the Domains as served, then the world's strand (serial 100) as `strand`, an
  `OWWorldStrand` read by `OWStrand::Served` (each slot `{id, name}` or empty, `same` as served). Six null slots read
  as an empty strand, the world having none or its story being out of the key's view; a packet with no `strand` (a
  server from before serial 100) leaves `strand` absent; an answer with no packet (a player's join answer) reads
  none. `ToJson` writes the packet in the charter profile's order, the strand fourth, and only when it was served.
  `CharterOf` still reads the three aids alone.
- `OWStrand::StrandOf(world, reader)` in the core (`OWStrand.h`): the strand profile's reader (schema-dist
  `profiles/strand.md`, serial 98), a world's strand as one reader sees it through the lens reader's own view: the
  story the World's `x_strand` names, one of its events, that event's place, the story's `protagonist`, where the hero
  is now, and whether then and now are one place by id (`OWWorldStrand`, `ToJson()` the profile's six keys). A slot
  holds only its own kind, no slot is filled from another, a list's order is never read, and a story the reader knows
  only as a stub fills its own slot alone. Only the story's id is required (serial 99): the event and the place null
  or absent read as unset, a place with no event is an empty place, and any other value there (an empty string, a
  number, an object) is no mark, as is a story that is not a string. A multi-link that is not a list lists nothing; a
  nameless slot reads an empty string; the public rung reads only a world open to anyone. Held to the profile's
  fixture by its sha256. Not yet in the plugin's Blueprint library.
- The plugin in a packaged game: the host's game target built, cooked and staged by BuildCookRun (Win64 Development),
  and run outside the editor with `-OWWorld=<folder or .owworld>`, `-nullrhi`. It opens the world through `UOWLibrary`,
  logs the element count by type, an address written and read back, a step in the world's calendar, the Open with rows
  online and offline, and exits 0 by itself; a refused or missing world logs its reason and exits 2. Run on Sikelia's
  folder (20570 elements), the conformance set's `pass-good.owworld`, Moppetopia (its calendar) and two refusals.

- The Open with rows offline, as the npm SDK 4.118.0 and the Python package 0.96.0 give them: `OWOpenerSurface::online`
  (default true; `online` in `OpenersForJson`'s surface, anything but a boolean refused by name) and
  `FOWOpenerSurface.bOnline` on Blueprints. Offline, every row whose href is a web address (`http:` or `https:`, in any
  case) says "Needs a connection", the site's own row included, after "You are here" and before the browser, sign-in
  and phone words; a row whose link opens an app keeps its own word, and every href stays. Held to the packages' shared
  fixture, now 54 cases (sha256 `5a9ebbc8...`), and to an exact-refusal test for `online` beside it.
- Blueprint graphs built, compiled and run in the editor's automation tests (`OnlyWorlds.Graph.Pins`, `.Run`): a
  function graph of real K2 nodes over every door, compiled by the Kismet compiler with no error or warning, its
  answers the core's on every element of Sikelia and Moppetopia. The editor's answer to the open question: no
  generated struct's `TOptional<int64>` member gets a pin on a Break or a Make node (70 members). The module links
  `UnrealEd` and `BlueprintGraph` in an editor target only, for these tests.
- The address, the Open with rows and the names on Blueprints: `UOWAddresses` (`ParseAddress`, `WriteAddress`, the
  `FOWAddress` struct with a `bHas` flag per part, so an empty string refuses as that part would), `UOWOpeners`
  (`OpenersFor` an element of an opened world or the world itself, `OpenersForAddress`, over the baked tools list;
  `FOWOpenerSurface`, `FOWOpener`) and `UOWNames` (`TypeWord`). A refusal is `false` and the reason. Each function is
  held by automation tests that call it through reflection as a graph does: the address fixture's parse and format
  cases, the openers and names fixtures where a Blueprint pin can carry a case, and every element of Sikelia.
- `OWNames::TypeWord(world, type, supertype, many)`: a world's own word for a type, the names profile's `x_names`
  on the World (schema-dist `profiles/names.md`), a port of the npm SDK's `typeWord` and the Python package's
  `type_word`. The supertype's entry first, its key trimmed and folded as the room profile reads (`OWMessage::Trim`,
  `Fold`), then the type's, else absent for the standard's name; a value that is not a names map is absent
  everywhere. `version` is the number 1 in any spelling (`1.0`, `1e0`), never `true` or `"1"`; a `types` or
  `supertypes` key present and null refuses the map, as npm reads it. Held to the profile's 23-case fixture (its
  sha256 held to `MANIFEST.json`). Core only, no Blueprint function yet.
- The review profile's rule 1 held by the npm and Python packages' 24 shared cases (npm `test/review.test.mjs`
  at 4.102.2, Python `tests/test_review.py` at 0.84.1), same names and order, against `OWLens::IsProposed`: whether
  a reader leaves an element out as proposed, a doubt included. The reader is unchanged; three mutants of it (an
  empty list or object counted, a null mark counted, a mark string untrimmed) each fail the cases.
- The room profile's conformance fixture (schema-dist `profiles/room.fixture.json`, its sha256 held to
  `MANIFEST.json`) run against `OWLens::IsRoomElement`: all 32 cases, each in the room exactly when the pair and
  the mark both hold. The reader itself is unchanged; four mutants of it (the mark or the pair ignored, a mark
  string untrimmed, the pair unfolded) each fail the cases.
- `OWCharter` in the core, the charter profile's reader (schema-dist `profiles/charter.md`): `CharterOf(world, reader)`
  (the profile's `charterOf`: the packet `{charter, guide, domains}` as one reader sees the world, the Charter
  `{id, name, rules, skill}` and the Guide `{id, name}` the newest marked ones, the Domains `{id, name, sentence, hubs}`
  in the Guide's order, then by folded name and id), `DomainsOf`, `IsCharterElement` (the pair and the mark),
  `ReadingAidOf` (the pair alone), `FirstLine` and the profile's tables. It reads who sees what, and the body each
  reader is served, through `OWLens`'s own view. keel's reading aids (`reading_aids`, `charter_skill`) are the rule
  followed: the Charter is read whole as stored, so a guest who knows it only as a stub still reads its rules and
  skill, and a skill id matches an Object's whatever its case. A proposed element is in no reader's view here, as in
  the lens reader. Tested by every case of the profile's fixture (18 `charter`, 5 `element`).
- `OWGraph` in the core, the lens profile's graph section: `WorldGraph(world, reader, options)` (the profile's
  `worldGraph`: the nodes by id with their colour word and icon from `OWPresentation`, their marks and `known_of`; the
  edges by source, field and index, the index the reader is served; `edges_cut` and `cut` by reason; `unreadable`; or
  `refused` naming a flag asked from the wrong rung), `DegreeOf`, `OutDegreeOf` and the profile's tables. It reads
  who sees what, and a lens's kept and cut, through `OWLens`'s own view and resolution. keel's graph reader for the
  profile is the rule followed. Tested by the fixture's 39 graph cases (every case of the lens fixture now runs) and
  the profile's invariants over each.
- `OWPresentation` in the core: the presentation sidecar (schema-dist `presentation.json`), generated by
  `codegen/generate_presentation.py` into `Core/Private/OWPresentation.generated.cpp` (`--check` fails on drift):
  `Order()` (the colour words, `colors.order`), `FamilyOf`, `IconOf` and `PublicOf` per type. A family word not in
  `colors.order` fails loudly, naming the word: the generator writes nothing, and the generated table holds the rule as
  a `static_assert`. `OWLens::PublicFieldsOf` reads it in place of its copied table. Tested against the vendored file
  (`tests/test_presentation.cpp`) and by `codegen/test_generate_presentation.py`.
- `OWLens` in the core, the lens profile's reader: `Resolve(world, lens, reader, options)` (the profile's `resolveLens`:
  the kept ids in the profile's order, `show`'s rows, the cut counted by reason, `notes_ignored`, the mail part, or
  `unreadable` naming the key), `IsLens`, `IsTemplate`, `CheckKeys` (the legal values of `x_lens`), `LensesInUse`
  (where a seat's choice lives), `DateOf` (the profile's date table), `IsRoomElement`, `IsReadingAid`, `IsProposed`
  and the profile's tables. keel's reader (`elements/lens.py`, with the bodies `elements/serialize.py` serves each
  reader) is the rule followed; the mail rule reads through `OWMessage`. Tested by the fixture's 114 shape, keys, uses,
  resolve and invariant cases, the tables held to the
  fixture, the field table to `schema.json` and the stub's public fields to `presentation.json`.
- `OWOpeners::OpenersFor(tools, kind, address, surface)` in the core: the rows of an "Open with" menu for a world
  (`"world"`) or one of its elements (`"element"`), a port of the npm SDK's `openersFor` and the Python package's
  `openers_for`. The site's page comes first, then each listed tool with a link for that kind, in the list's order,
  each an `OWOpener` (`id`, `name`, `href`, `state`: the row's word in sentence case, or none). The address is
  `OWAddressParts` or an `OWAddressReading`; `OpenersForJson` takes the tools, the address and the surface as JSON.
  An `OWOpenersResult` answers: `rows` when `ok`; else `reason`, the address profile's refusal, or an empty `reason`
  and a `message` naming the key. The whole address is checked by the writer, so a malformed form, lens or moment
  refuses (`bad_form`, `bad_lens`, `bad_moment`), as the npm SDK 4.110.0 and the Python package 0.91.0 do. Tested
  by the packages' shared fixture (45 cases, held by its sha256). Core only: no Blueprint function yet.
- `OWTools::All()`: the OnlyWorlds tools list (github.com/OnlyWorlds/tools, `tools.json` format 1) baked in at commit
  `86208c8`, the keys `OpenersFor` reads. The list is vendored at `codegen/tools/tools.json` and pinned in
  `codegen/tools-pin.json`; `codegen/generate_tools.py` writes `Core/Private/OWTools.generated.cpp` and `--check`
  fails when the two disagree. A tool listed after a release is offered from the next one. The Runtime module
  compiles both new files with the rest of `Core/Private`, with no list to change.

### Changed

- The tests read their optional inputs only from the environment: `OW_SIKELIA` and `OW_MOPPETOPIA` (two large real
  worlds) and `OW_NORMALIZATION_TEST` (Unicode's NormalizationTest.txt, 15.1.0), with no default. In the core's runner
  an input not given is a skip that names its variable; an automation test of a world not given adds a warning and
  does not run, and a world named but not there still fails. `tests/check_writer.py` takes the reference checker's
  folder from `--run-py` or `OW_RUN_PY`.
- The plugin's automation tests are compiled only inside this repository (`OW_REPO_TESTS`, set by
  `OnlyWorlds.Build.cs` when `codegen/schema-dist/` is two folders above the plugin): a copy of the plugin in another
  project lists none, where before each one failed for want of its files.
- `OWClient::Me`'s comment, in the core, and the Blueprint node `ReadMe`'s tooltip: the PIN is sent on `GET /me`, so
  a wrong PIN shows on this call first, which makes it the connection test for a key that can write; beside a key
  that cannot (a read key, a player's), onlyworlds.com never reads a PIN. The TypeScript SDK 4.185.0's sentence on
  `me()`. Docs only: nothing is sent differently.
- `OWGraph::WorldGraph`, in the core: a co-builder reads the graph as a keeper (the lens page, serial 140). The flags
  `hidden` and `proposed`, and the `hidden` and `proposed` counts in `cut` and `edges_cut`, are a keeper's (the owner
  or a co-builder), where they were the owner's alone, so a co-builder's unlensed graph is answered as the owner's is
  on the same inputs; `not_visible` and `anchor_not_visible` stay the owner's. `OWGraph::OwnerOnlyEdgeReasons()` now
  holds those two, the new `OWGraph::KeeperOnlyEdgeReasons()` holds `hidden` and `proposed`, and `OwnerOnlyFlags()`
  keeps its name (the fixture's key) for the two flags a keeper may ask. Every case of the lens fixture's `graph` kind
  passes. The Blueprint layer (`UOWGraph`, `OWGraphLibrary.h`) still says the owner's alone in its docs, and its
  automation tests still count 56 graph cases: a plugin build's.
- The reading aids and the strand say what type each of their elements is (the charter and strand profiles, serial
  133), in the plain C++ core: `OWCharterLaw::type` (`law`), `OWCharterGuide::type` and `OWCharterDomain::type`
  (`construct`), and `OWStrandSlot::type` (the kind the slot holds, `location` for `now`), each the element's own type
  as the lens folds it, written beside `id` by `ToJson` (`{id, type, name, rules, skill}`, `{id, type, name}`,
  `{id, type, name, sentence, hubs}`, each filled slot `{id, type, name}`). A reader handed the packet alone fetches an
  id by its type. `OWCharter::Served` and `OWStrand::Served` keep a served `type`, and an entry served without one (a
  keel from before serial 133) reads its fixed type. Every case of serial 133's two fixtures passes. The Blueprint layer (`FOWCharterLaw`, `FOWCharterGuide`,
  `FOWCharterDomain`) does not carry `type` yet.
- A test in the core holds what `OWCharter::Served` hands over from each served entry: its kind's named keys in the
  charter page's shape, the Charter `{id, type, name, rules, skill}`, the Guide `{id, type, name}`, each Domain `{id,
  type, name, sentence, hubs}` and each hub `{type, id}`. A key the page does not give (a host's `description`, say)
  is dropped, as it always was: the page's packet carries none of the text an AI reader follows, which it reads from
  the element whole. Nothing the core sends or reads changed.
- The plugin's module compiles with precise floating point on every target (`FPSemantics = FPSemanticsMode.Precise`
  in `OnlyWorlds.Build.cs`). A game, client or server target defaulted to MSVC's `/fp:fast`, so a packaged game
  compiled the core under it, where the compiler may reorder arithmetic and, on a CPU target with FMA, fuse a multiply
  and an add into one rounding. The layout must round each operation as JavaScript does: built with `/fp:fast
  /arch:AVX2`, the layout twin found 1,268 of 1,405 by-kind graphs and 182 of 705 around runs off. A game target's
  build now passes `/fp:precise` (`-ffp-contract=off` under clang) and its layout object holds no fused instruction.

- An address found in prose (the address page's "An address in prose", schema-dist serial 123), the TypeScript SDK's
  `readOwLinkAt` and the Python package's `read_ow_link_at`. In the core, `OWAddress::ReadAt(text, index = 0)`
  answers an `OWAddressFound` (`reading`, `end`): the address that starts exactly at `index` and the index just past
  it, or nothing when the text there is not an address. Where it ends is the grammar's, never the next space's: after
  the path only `@` and a moment and then `?lens=` and a lens; any other query key, a fragment and a full stop are
  prose. In the site's form the run after `/w/` is read whole (exactly an id's form is the id, any other legal slug the
  slug, else no address), and a run followed by a letter of any script, a combining mark or an underscore is cut
  inside a word and is no address, the character after it decoded whole from its UTF-8. The core's `index` and `end`
  are UTF-8 byte offsets. For Blueprints, `UOWAddresses::ReadAddressAt(Text, Index, Address, End)`, whose `Index` and
  `End` count the FString's UTF-16 units, as the TypeScript SDK's do. `OWUnicode::IsLetterOrMark` reads general
  category L or M from a table `codegen/generate.py` now emits (725 ranges of the vendored UnicodeData 15.1.0). The
  address fixture's 61 prose cases, skipped by kind until now, run in the core's runner and in the plugin's automation.
- `OWAddress::ReadAt` and `UOWAddresses::ReadAddressAt` answer nothing when the address would begin inside a word
  (schema-dist serial 127): after a letter of any script, a combining mark or an underscore (`elbow://object/<id>` and
  `_ow://…` are prose), the same set that cuts a run after it; a hyphen, a digit, white space, punctuation or the start
  of the text before the prefix does not glue. The character before the index is decoded whole from its UTF-8, so a
  letter past ASCII (two to four bytes) glues as any letter does; bytes that are not UTF-8 do not glue. Two addresses
  written back to back read as two after an id that ends in a digit and as one after an id that ends in a hex letter.
  The address fixture's fifteen new prose cases run in the core's runner and the plugin's automation: the core's
  fixture loop walks each case's code point `index` into its UTF-8 byte offset (it held every case ASCII before its
  index until now), and the plugin's reads `index_utf16` where a case gives it, the FString's UTF-16 units.
- Every address in a text (the address page's find-all, schema-dist serial 128), the TypeScript SDK's `findOwLinks`
  and the Python package's `find_ow_links`. In the core, `OWAddress::FindAll(text)` answers each `OWAddressFound`
  `ReadAt` reads at a place where either prefix starts, in order; `OWAddressFound` gains `start`, the address's first
  byte. In the plugin, `UOWAddresses::FindAddresses(Text)` (BlueprintPure) answers an array of the new
  `FOWAddressFound` (`Address`, `Start`, `End`, the FString's UTF-16 units). The search goes on from the end of each
  address found, so no two overlap and a prefix inside an address is no start, and two addresses written back to back
  are found as two where `ReadAt` ends the first. The address fixture's two `prose-all` cases run in the core's runner
  and the plugin's automation.
- `OWReport::ThreadsOf(narratives)` in the core (`OWReport.h`), the report profile's rule 9 (schema-dist serial
  120): the reports among the Narratives, as served and in that order, grouped by `parent_narrative` as written.
  `OWReportThreads` holds `parents` (each report's parent: `none`, `report`, `board`, `missing`, `other` or `self`),
  `groups` (`{parent, kind, reports}`, a report's thread or a board entry's talks, the reports in the message
  profile's `created_at` order through `OWMessage::InCreatedOrder`) and `lints` (`chain`, `self`); `ToJson()` is the
  fixture's shape. A report and a board entry are the room profile's pairs with the mark, read by
  `OWLens::IsRoomElement` (`OWReport::IsReport`, `IsBoardEntry`). A parent is never trimmed before the lookup (only
  an empty or White_Space-only one reads as none), a parent that is no string reads as none, and of two elements with
  one id the first is read; the npm SDK 4.159.0 and the Python package 0.120.0 read these the same. Held to the
  profile's fixture (`profiles/report.fixture.json`, 20 thread cases, each its own test) and to the packages' corner
  vectors. Core only: no Blueprint face yet.
- `OWMapSpace::LayoutOf(map, maps, pins)`, the map-space profile's layout reading (rules 8 to 10, serial 110): one
  Map's `OWMapLayout`, whose `ToJson()` is `{layout, ground, hand}`. `layout` is the Map's `x_layout.method` when
  `x_layout` is an object whose `method` is a non-empty string (`"hand"` a board, `OWMapSpace::Board`; a method no page
  names answers itself), else none. `ground`, only on a layout map, is the id in `x_layout.settings.ground.map` when it
  names a Map in `maps` other than this one, else none; its size is not returned. `hand` is the ids, by code point, of
  this Map's Pins a new lay-out keeps: every Pin on a board, the Pins whose `x_hand` is the JSON `true` on any other
  layout map (`1`, `1.0` and `"true"` are not), none on a plain Map. `pins` may hold every Pin the caller has: the
  reader keeps those whose `map` names this Map, reads rows as `MapSpaceOf` does (a row without a non-empty string id
  is no element, a Map row without one no layout map; the last row served for an id) and counts a Pin whose element
  it cannot see. A caller's mistake (a `map` that is not an object, `maps` or `pins` not a list) is named in `error`
  and reads nothing. Parity with the TypeScript SDK 4.142.0's `layoutOf` and the Python package 0.110.0's
  `layout_of`: every one of the fixture's 21 `layout_cases`, whole answers in key order, and the two packages' vectors
  beyond the fixture. `MapSpaceOf` is unchanged. Core only: there is no Blueprint door.
- `OWTools` repinned at the tools list's `aa00969` (tools.json sha256 `2140d2b9…`): one new row, the OnlyWorlds mapper
  (`mapper`, listed, client `mapper`), with a world door and an element door that need an account, open a public
  world with none (`opens_public`), skip an element in map space (`element_skips: ["map_space"]`) and open every type
  (`element_types: null`). So the Open with menu offers it, last, on a world's menu and on every element's, a Map, a
  Pin or a Marker held as served excepted (a Zone is content); the public's row is live, as Atlas's is. Seven rows
  baked where there were six; every menu of a world or an element outside map space has one row more.
- `OWTools` repinned at the tools list's `53a05e4` (tools.json sha256 `198f62a2…`), the list the TypeScript SDK's and
  the Python package's pins name: one new row, Windrose (`windrose`, listed), with no `open`, so the Open with menu
  offers it nowhere. No other row's door changed (Little Lens's `element_skips` is only re-wrapped in the list). Six
  rows baked where there were five.
- `OWTools` repinned at the tools list's `0a7539c` (tools.json sha256 `f1fac743…`), the list the TypeScript SDK
  4.158.1 bakes and the Python package 0.120.0 pins: one new row, Subs (`subs`, listed), whose only door is an
  element's, for a Character (`element_types: ["character"]`, needs an account), so the Open with menu offers it
  beside a Character and on no world. No other row changed.
- `OWTools` repinned at the tools list's `9452529` (tools.json sha256 `8905defb…`), the list the TypeScript SDK
  4.133.1 bakes: Atlas's row carries `opens_public: true` (its `needs` stays `account`), so a world's public page
  offers Atlas live. The generator bakes the key only on a row that carries it.
- A tools-list row can say it opens a public world with no account: `OWToolOpen::opens_public`, read from the row's
  `open.opens_public`. On a world's public page a row with `needs: account` and `opens_public: true` is live instead
  of "Needs an account"; anywhere else it reads as its `needs` says. Absent reads as false. A value that is not true or
  false, or true beside a `needs` other than `account`, is refused by name. The same rule as the TypeScript SDK
  4.133.0; the shared openers fixture at 110 cases.
- A world drawn by the packaged game. The plugin's frame scene moves out of the frame test into the runtime,
  `OWFrame` (`Public/OWFrame.h`, C++): `RootMap` (the Map with no `parent_map`, its Pins with an x and a y),
  `MapImage` (the first `.png` under `media/<map id>/base-image/` among the world's files, a folder's or an
  `.owworld` file's, as a transient texture), `NewFrameWorld` and `EndFrameWorld`, `LayOut` (the plane and one sphere
  per pin, with the caller's materials), `PlaceCamera`, `MeshesWaiting`, `Shoot` and `SavePng`.
  `OnlyWorlds.Frame.MoppetopiaRootMap` builds its frame through them and asserts what it asserted before. The host's
  game takes `-OWFrame=<a .png path>` beside `-OWWorld`: after its readings it lays the root Map out with a material
  cooked into the pak, waits for its meshes' scene proxies (a cooked game makes one only once the pipeline states have
  precached), shoots, writes the PNG, and finds each marker again in its pixels (exit 3 when one is not there). A new
  exit 5, with nothing written, when it cannot draw: no PNG path, no renderer (`-nullrhi`), no root Map with a size,
  the material or the engine's meshes not in the pak, a write that fails. The material, `/Game/OW/M_OWFrame` (unlit,
  `MapImage` times `Tint`), is written by a new commandlet in the host's editor module (`-run=OWMakeFrame`);
  `Host/Config/DefaultGame.ini` also cooks `/Engine/BasicShapes`, which the frame loads by path.
- A struct's JSON merged into its element as read, so an upsert keeps what a struct cannot hold (schema-dist's
  `extension-passthrough`: extensions merged back on write, never dropped). `UOWElementJson::MergeElementJson(
  ElementJson, StructJson, Merged, Reason)`, pure, hand-written, one function for every type
  (`Public/OWElementJsonLibrary.h`; the merge itself `OWModelWrite::Merge`): the element's JSON as read
  (`UOWWorld::GetElementJson`, or a read node's) with each key of a `Get<Type>Json` door's JSON laid over it in place,
  and every other key kept in its place and order (extensions, a newer schema's keys, `type`, `world`, the server's
  stamps, which the write nodes strip or keel drops). An unset over a set value lands; over an unset or absent one the
  read's form is kept, and an integer of the same value keeps the read's spelling, so an unchanged struct merges back
  to the element as read. A key the read lacks and the struct sets is appended. The read's id when the struct's is
  `""`; two different ids, an id that is not a string, and text that is not a JSON object on either side are `false`
  with a `Reason` naming the side. Each door's tooltip now names the merge. Held by `OnlyWorlds.Models.Merge.RoundTrip`
  (every element of Sikelia and Moppetopia), `.Changes`, `.Ids`, `.Refusals`, `.Upsert` (the body sent carries the
  extensions and none of the read-only keys) and `.Function`.
- A generated struct back to its element's JSON, so a graph can write what it read. `OWToJson(const FOW<Type>&)`
  per type (`OWModelsJson.h`, beside `OWFromJson`), for C++, and on Blueprints `UOWElements::Get<Type>Json(<Type>)`,
  pure, the text a write node takes (`GetCharacterJson`, ...: 22 new functions, no new struct). Every schema field is
  written in the schema's order, an unset one as keel serves it (a string `""`, an integer without its `bHas` and a
  link `null`, a link list `[]`, the Pin's pair `""` and `null`); never `world`, `type` or the stamps; the id left out
  when it is `""`. A struct holds no extension key: an `UpsertElement` of its JSON clears the element's extensions,
  a `PatchElement` keeps them, and each door's tooltip says so. Generated by `codegen/generate_models.py`, on new
  helpers beside the reading ones (`Private/OWModelWrite.h`); the generator now refuses a member named as its own
  locals. Held by `OnlyWorlds.Models.Write.RoundTrip`, `.Unset`, `.Doors` and `.Node`.
- A Blueprint graph saved as an asset, cooked into the pak and run by the packaged game. The host gains an
  editor-only module, `OWHostEditor`, whose commandlet (`-run=OWMakeGraph`) writes `/Game/OW/BP_OWBootGraph`
  (`ReadWorld(Path, Id) -> ElementCount, ElementName, Error` through `UOWLibrary::OpenWorldFolder` and the opened
  world's `GetElementCount` and `GetElementName`) and `/Game/OW/BP_OWBootGraphWrong` (the world's name wired into
  `ElementName`, a graph that compiles and answers wrong). `Host/Config/DefaultGame.ini` cooks `/Game/OW` although
  no map references it; the folder is generated and ignored. The game's `-OWGraph` (bare, or `=<a soft class path>`)
  calls the graph after its own readings and compares the two: exit 3 when they differ, a new exit 4 when the class or
  its `ReadWorld` is not there.
- The API client's element writes on Blueprints, on the read nodes' base: `UOWClientWrite` (`CreateElement`,
  `UpsertElement`, `PatchElement`, `DeleteElement`, `EditElementLinks`) and `UOWClientBulk` (`BulkWrite`), each an
  async node with `OnSuccess` and `OnFailure`, the element in and out as JSON text, `If-Match` as `bHasIfMatch` and
  `IfMatch`, `IdempotencyKey` on a create and a bulk. A bulk answers an `FOWBulkResult` (`bErrors`, `Items` of
  `FOWBulkSlot`, `bWasReplay`, `Failed`, `SucceededCount`, `bAllSucceeded`); its items are `FOWBulkItem`s.
  `FOWClientConfig` gains `Client` (X-OW-Client, `""` for `unreal-sdk`) and `bAgent` (X-OW-Agent); `FOWApiError`
  gains `bIsProposed` and `Proposal` (a 202 proposal, as the core reports it: an error of status 202) and `Current`
  (a 412's element now). The core's refusals reach `OnFailure` with nothing sent; so does element text that is not
  JSON, the node's own. Held by `OnlyWorlds.Client.WriteNodes.*` through the read nodes' fake transport, now shared
  (`Private/Tests/OWFakeTransport.h`). The plugin now has 53 structs.
- The element writes in the core's API client: `OWClient::Create`, `Upsert`, `Patch`, `Delete`, `EditLinks` and
  `Bulk`, ported from the Unity SDK's `OWClient` and held to keel's wire document. Each body is a copy cleaned by
  `OWClient::Sanitize` (`ReadOnlyFields` left out, a null scalar string sent as `""`, extension keys untouched) and
  written compact; a known-of stub (`IsKnownOf`), a body that is not an object, a negative `if_match`, an empty bulk
  or a value that is not one path segment is refused with nothing sent, and so is any write from an account token
  or a keyless client. Every write sends the PIN and `X-OW-Client` (`OWClientConfig::client`, keel's
  `[a-z0-9-]{1,32}`, `unreal-sdk` by default), `X-OW-Agent` on a client declared one (`OWClientConfig::agent`),
  `If-Match` on a patch, a delete and a link edit (`OWWriteOptions`), `Idempotency-Key` on a create and a bulk.
  `OWId` mints the ids an element without one gets: a UUIDv7, or under an idempotency key the UUIDv5 the Python
  package, the Unity SDK and the TypeScript SDK derive, so a keyed retry sends the same body. A bulk answers an
  `OWBulkResult` (`errors`, `items` of `OWBulkSlot`, `was_replay`; `Failed`, `SucceededCount`, `AllSucceeded`). New
  on `OWApiError`: `proposal` and `IsProposed` (a 202 on an upsert, a patch or a link edit, kind `Api`),
  `IsPreconditionFailed` with `Current()`, `IsIdConflict`, `IsIdempotencyConflict`, `IsKnownOfNotWritable`. The
  wire tests now record every write on every world key and an agent seat, and hold each body key to what keel
  declares on that operation (a bulk item's element to its type's create). On Blueprints: the entry above.
- The lens, its graph and the charter on Blueprints, over an opened world read as the core reads a snapshot (every
  element as served, world.json's `time_current` as its now, the hidden mark on each body). `UOWLens`: `GetLenses`,
  `IsLens`, `IsTemplate`, `LensesFor` (the membership's choice, else the Character's `x_lens_uses`), `IsHidden`,
  `IsProposed`, `IsRoomElement`, `IsReadingAid`, `DateOf`, and `Resolve` (a lens by id) and `ResolveJson` (a lens body
  as JSON text) for an `FOWLensReader` (`EOWLensRung`, `Character`, a guest's `Whole` and `KnownOf`, `bOwnerCounts`)
  and `FOWLensOptions` (`AsOf`, `Clock`, `MembersJson`), answering an `FOWLensReading` (`Kept`, `KnownOf`, `Rows` as
  JSON text, `Cut` of `FOWLensCut`, `NotesIgnored`, `Mail` of `FOWLensMail`, `Unreadable`). `UOWGraph`: `Read` (the
  core's `WorldGraph`; `FOWGraphOptions`: a lens by id or body, its reading, the five flags) answering an
  `FOWWorldGraph` (`FOWGraphNode`, `FOWGraphEdge`, `EdgesCut`, `Cut`, `Unreadable`), a flag from the wrong rung refused
  by its word; `DegreeOf` and `OutDegreeOf` (`FOWGraphDegree`). `UOWCharter`: `CharterOf` and `DomainsOf` over the world
  (`bOpen` for a world open to anyone), `ReadingAidsOf` over a front door's packet as JSON text (the `ReadMe` node's
  answer), `IsCharterElement`, `ReadingAidOf`, answering an `FOWReadingAids` (`FOWCharterLaw`, `FOWCharterGuide`,
  `FOWCharterDomain`, `FOWCharterHub`, and a served strand as JSON text). The names are the Unity SDK's, the behaviour
  the core's. Held by automation tests on worlds built in memory, every case of the lens profile's fixture (201) and
  of the charter profile's (27) through the libraries, every function through reflection as a graph calls it, and
  Sikelia's graph against the core's. The plugin now has 50 structs (`OnlyWorlds.Graph.Pins` counts them).
- The API client's read calls on Blueprints: an async node per call of `OWClient`, each with `OnSuccess` and
  `OnFailure`. `UOWClientRead` (`ReadHealth`, `ReadWorld`, `ReadMe`, `ReadMembers`, `ReadElement`: the body as JSON text),
  `UOWClientList` (`ListElements`: a page's rows as JSON text, `bHasMore`, `NextCursor`), `UOWClientListAll`
  (`ListAllElements`: every page, or no half list) and `UOWClientChanges` (`ReadChanges`, `ReadChangesHead`: an
  `FOWChangesPage` of `FOWChange` rows). `ReadMembers` answers the JSON array `UOWMessages` takes as `MembersJson`. A
  node is configured by an `FOWClientConfig` (key, PIN, world, base URL, page size) and fails with an `FOWApiError`
  (`EOWApiErrorKind`, the status, keel's envelope, `Retry-After`, the resync's reason, the printed line); the list's
  options are an `FOWListOptions`. Each node builds its own client on `FOWHttpTransport` and answers on the game
  thread; the core's refusals answer inside the activation with nothing sent. A node stays in the root set until it
  answered, once; `SetTransport` (C++ only) gives it another transport before it is activated. Held by
  `OnlyWorlds.Client.Nodes.*` through a fake transport (no network): every node on seven credentials, the options,
  the answers, the errors and refusals, one answer only, a garbage collection in flight, a node activated through
  reflection with its members read by `UOWMessages`, and the editor's pins. The plugin now has 35 structs.
- The message profile on Blueprints: `UOWMessages`, over an opened world, each element asked by its id as the API
  serves it (a body that names no type takes its folder's). `GetMessages` and `GetNotes` (ids in `created_at` order),
  `IsMessage`, `IsNote`, `RecipientsOf`, `IsAddressedTo`, `IsToEveryone`, `HasUnseenRecipients` (`EOWUnseenRecipients`:
  `Yes`, `No`, `Unknown` for a keyless reader), `IsSentBy`, `ThreadOf`; and against the members list as JSON text (what
  `OWClient::Members` answers; `""` for no list) `SenderStatus` (`FOWSender`: an `EOWSenderStatus`, `Claimed`,
  `WrittenBy`), `EditedBy` (`FOWEdited`), `ReadMarkOf`, `UnreadFor` and `NoteOf`. A call that reads the members list or
  a read mark refuses as `false` and the reason (no world, no such element, members text that does not parse); every
  other call reads an id the world does not hold as the profile's no. The names are the Unity SDK's `OWMessage`'s, the
  behaviour the core's. Held by automation tests that call every function through reflection as a graph does: a world
  built in memory, the profile's 88 fixture cases and 76 of the 79 readings beside it, and every element of Sikelia.
  The plugin now has 30 structs (`OnlyWorlds.Graph.Pins` counts them).
- `OWMapSpace::MapSpaceOf(elements)`, the map-space profile's reader (schema-dist serial 105, `profiles/map-space.md`):
  over the elements as served, `{maps, zones, pins, out}` in the Map's pixels, z an elevation and never a height. A
  Map's frame (`width` and `height` measured from its own points, marked `extent: "points"`, when not written whole;
  `depth`; `z_max`; `scale` from `x_metres_per_pixel` when positive), a Zone's outline per Map from its Markers by whole
  `order` (a Marker without one after every ordered one, ties by id; `shape` `polygon` unless `line`), a Pin's point
  with its element as both wire keys or neither, and what is left out counted once by reason (`no_point`,
  `no_markers`, `dangling`, `no_map`). Whole numbers by value (`2.0` is 2), ids by code point. Parity with the
  TypeScript SDK 4.129.0's `mapSpace` and the Python package 0.104.0's `map_space` at serial 105 (serial 106 below);
  held to the profile's fixture, 34 cases since serial 106. Core only: there is no Blueprint door.
- `OWGraphOptions::reading_aids`, a fifth flag on `OWGraph::WorldGraph` (schema-dist serial 104, the lens profile's
  "Out by default, a flag brings each back"): the reading aids, the charter, its guide and its domains (by the pair and
  the mark `x_charter_of`), come back into an unlensed graph, each node marked `reading_aid`; without it they stay out,
  counted `reading_aid`, as before. Any signed reader may ask it; a public reading (the owner reading as the public
  too) is refused by name, last in the refusal order `hidden`, `proposed`, `rooms`, `map_space`, `reading_aids`. A
  flag still never widens a lens, and a reading aid a lens keeps now carries the `reading_aid` mark, as a room element a
  lens keeps carries `room`; a node's marks run `room`, `hidden`, `proposed`, `reading_aid`. `OWGraph::Flags()` lists
  five. Parity with the TypeScript SDK's `readingAids` and the Python package's `reading_aids`. Core only: there is no
  Blueprint graph door.
- `OWOpeners::OpenersFor(tools, kind, address, surface, OWOpenersOptions{&body})` and `OpenersForJson(..., &options)`:
  no row for a tool that cannot open the element. The tools list's `open.element_skips` (`OWToolOpen::element_skips`)
  says what a tool's element door does not open, in the lens profile's graph section's words
  (`OWOpeners::ElementMarks()`: `room`, `hidden`, `proposed`, `map_space`, a Map, Pin or Marker, a Zone being content,
  and `reading_aid`). Given the element as served, a row whose door skips a mark it carries is left out, each mark read
  by the reader `OWGraph::WorldGraph` uses (`OWLens::IsRoomElement`, `OWLens::IsHidden`, new and now the lens view's
  own reader, `OWLens::IsProposed`, the type folded among `OWGraph::MapSpaceTypes()`, new, `OWLens::IsReadingAid`;
  `OWOpeners::MarksOf`); a test holds the menu and the graph equal on every element of the lens fixture's worlds.
  Without the element every row is there, as before (the options default to none, so every caller compiles as it
  did). Refused by name: options that are not an object, an unknown options key, an element for a world's menu or
  naming another id than the address, a skip word outside the list's, and skips on a row with no element door. Parity
  with the TypeScript SDK 4.126.0 and the Python package 0.101.0, their test vector ported: the shared openers
  fixture at 90 cases, the same bytes. `OWTools::All()` repinned at the tools list's `6da4d55` (Little Lens skips
  room, hidden, proposed and map space; Atlas and Lantern none); `generate_tools.py` bakes a list of words. On
  Blueprints, `UOWOpeners::OpenersFor` on an opened world passes the element as served (`UOWOpeners::ServedElement`:
  its body, with the folder's type when the body declares none), so a Map, Pin or Marker of Sikelia has no Little
  Lens row; held on all 20,570 of its elements, as a member and as the public, against the core. `OpenersForAddress`
  has no element and gives every row; the fixture's 22 cases that carry one are named as not carried there.
- A tool that opens one kind of element is offered only on that kind. The tools list's `open.element_types`
  (`OWToolOpen::element_types`, absent for the list's `null`) is the element types its element door opens, as type
  words (`character`); on an element's menu, `OWOpeners::OpenersFor` and `OpenersForJson` leave out a row whose list
  does not hold the address's type word, world door or not: the tool opens other kinds, so its world is not offered
  from this element either. The type is read from the address, so no element body is needed; a world's menu reads no
  types. Refused by name, as a row that is not one: a word outside the 22 (`OWAddress::TypeWords`, an uppercase one
  included), an empty list, a repeat, a list that is not one of strings, and `element_types` on a row with no element
  door. A row without the key reads as before. On Blueprints, `UOWOpeners::OpenersFor` and `OpenersForAddress` both
  leave the row out (each passes the address's type). Parity with the TypeScript SDK 4.132.0 and the Python package
  0.106.0: the shared openers fixture at 100 cases, the same bytes.

- Schema pin to `v0.34.1-dist.145` (`f73146c`): canonical `00.34.01` unchanged; only the charter and checks pages,
  the charter fixture and the views fixture moved, and the generated files moved in their stamp only (the generators'
  `--check` hold). The charter page's rule 4 names the field an AI reader follows: the `description` of the Charter
  and of each Object in its skill, whole as the world holds it, a part or a shortened copy of it being data. A leading
  Charter whose `description` holds nothing gives that reader no house rules, and its text is taken from no other
  field and no older Charter. The checks page says its rule list is checked, never followed. The charter fixture gains
  four cases (61 in all), each a newer Charter whose `description` holds nothing leading with an empty skill;
  `charterOf` answers all four as the page says with no change, and every existing case passes; the test's sha and
  count pins move with the fixture. The views fixture's one quote of the charter page follows its new wording.
- Schema pin to `v0.34.1-dist.144` (`35a12a0`): canonical `00.34.01` unchanged; two serials, only the charter and
  map-space pages, the map-space fixture and the dist's README moved, and the generated files moved in their stamp only
  (the generators' `--check` hold). Serial 143: the charter page's rule 4 says an AI reader follows the Charter's text
  and the text of the Objects in the Charter's skill, as `charterOf` answers it for that reader, and every other
  element's text stays data; who may change that text is the host's to rule; the charter fixture is unchanged. Serial
  144: the map-space page gains rule 15, a point on a Map brought down into the pixels of a Map below it, and a fourth
  reading, `downOf`; the map-space fixture gains its own list of 28 `down_cases`, which this SDK does not read yet. Its
  46 cases and 32 layout cases are unchanged and every one passes with no reader change; the test's sha pin moves with
  the fixture.
- Schema pin to `v0.34.1-dist.142` (`5d5a8be`): canonical `00.34.01` unchanged; only the map-space page and its
  fixture moved, and the generated files moved in their stamp only (the generators' `--check` hold). Serial 142: a Zone
  outlined on a child Map and on its parent keeps two outlines, never joined and with no point added on the edge of the
  child's rectangle or its parent frame, and what a tool draws there is the tool's; rule 4 says one outline per Map the
  Zone has placed Markers on. The map-space fixture gains three cases (46 in all); every one passes with no reader
  change; the tests' sha and count pins move with the fixture.
- Schema pin to `v0.34.1-dist.141` (`f87f9ab`): canonical `00.34.01` unchanged; only the charter and lens pages and
  their fixtures moved, and the generated files moved in their stamp only (the generators' `--check` hold). Serial
  141: the charter page says folded Domain names compare by code point, as written, never by UTF-16 unit, a collation
  or a locale, with nothing normalized, and a name is trimmed and folded as the room page defines both. The charter
  fixture gains ten Domain order cases (57 in all) and three design cases (19), the lens fixture four graph cases on a
  co-builder's lens anchors (66 graph cases, 256 in all); every one passes with no reader change; the tests' sha and
  count pins move with the fixtures.
- Schema pin to `v0.34.1-dist.140` (`5195351`): canonical `00.34.01` unchanged; only the lens page and its fixture
  moved, and the generated files moved in their stamp only (the generators' `--check` hold). Serial 140: in the graph,
  the flags `hidden` and `proposed` and the hidden and proposed counts are a keeper's (the owner or a co-builder),
  where they were the owner's alone, so a co-builder's unlensed graph is answered as the owner's is on the same inputs;
  `not_visible` and `anchor_not_visible` stay the owner's. The lens fixture gains six graph cases (252 in all); no
  answer on an existing case moved; the tests' sha and count pins move with the fixture.
- Schema pin to `v0.34.1-dist.139` (`fc46657`): canonical `00.34.01` unchanged; no schema file, `schema.json` or
  `views.json` moved, and the generated files moved in their stamp only, the layout anchor table in the fixture
  sha256 it names (no anchor moved; the generators' `--check` hold). Serial 137: a third default layout,
  `by-links-3d`, with its own fixture, which this SDK does not lay out yet; a member of a layout map's `placed` that is
  no non-empty string names no element (two `unplaced` cases, not read here); map-space reads a whole-number width,
  height or depth as written (four new `cases`, three new `layout_cases`). Serial 138: the hidden mark keeps an
  element from every reader but a keeper (the owner or a co-builder) and the one who made it; the lens fixture gains
  four cases, the report fixture three talk cases and the charter fixture three design cases. Serial 139: where a
  child Map lies on its parent, `x_parent_frame`, with the map-space fixture's `frame_cases`, which this SDK does not
  read yet. No answer on an existing case moved; the tests' sha and count pins move with the fixtures.
- Schema pin to `v0.34.1-dist.136` (`56f5c02`): canonical `00.34.01` unchanged; no schema file, `schema.json` or
  `views.json` moved, and the generated files moved in their stamp only (the generators' `--check` hold). Serial 135:
  the room page names a talk on an Object or a Construct (a line in the room that names one in its `objects` or
  `constructs`), the report page shows a report with the talk on each Object or Construct it links, and the charter
  page gives an Object or a Construct a design state, `in design` or `locked`, in a world where `CharterOf` finds a
  Charter for the reader; a Charter the hidden mark keeps from a reader is not that reader's. The room fixture gains
  `talk_cases` (13), the report fixture `talk_cases` (6) and the charter fixture `design_cases` (13); no existing case
  or answer moved, and `tests/test_room.cpp`, `test_report.cpp` and `test_charter.cpp` hold the new bytes to
  MANIFEST.json. Serial 136: the packet page's fourth work-item state, `standing`, its optional `x_packet_from` (who
  asked) and its first fixture, `packet.fixture.json`; this SDK reads no work item's state, so nothing here moves with
  it. The plugin's charter automation test reads the charter fixture's `cases` only, which did not move.
- Schema pin to `v0.34.1-dist.134` (`700f04b`): canonical `00.34.01` unchanged; no schema file, `schema.json` or
  `views.json` moved, and the generated files moved in their stamp only (the generators' `--check` hold). The strand
  page says no reader trims a member: one of white space alone is a string that names no element, so its slot is
  empty, and the empty string in any of the three members, `narrative` too, is no mark. The strand fixture holds 42
  cases on 39 worlds (thirteen more); `tests/test_strand.cpp` reads it from the vendored folder, held to
  MANIFEST.json, and every case passes with no change to `OWStrand`. The checks page's specimen is one world's own
  house rules, a specimen of the form and not a set to adopt (no rule or case moved), and the lens page says a lens is
  read for its reader, never for the Character whose draught it is read beside. No plugin test reads the strand
  fixture.
- Schema pin to `v0.34.1-dist.133` (`6c28fc1`): canonical `00.34.01` unchanged; no schema file, `schema.json` or
  `views.json` moved, and the generated files moved in their stamp only (the generators' `--check` hold). The charter
  and strand pages say what type each element of their packets is, a hub is an element of the kind its link field links
  to (an id of another kind, or of no element, names no hub), and every type compared to a kind is trimmed and folded
  as the room profile defines it. The charter fixture holds 47 cases (six more), the strand fixture 29 on 26 worlds
  (two more); `tests/test_charter.cpp` and `tests/test_strand.cpp` read them from the vendored folder, each held to
  MANIFEST.json, and every case passes. The plugin's charter automation test still counts 35 charter cases.
- Schema pin to `v0.34.1-dist.132` (`c2a4652`): canonical `00.34.01` unchanged; no schema file, `schema.json` or
  `views.json` moved, and the generated files moved in their stamp only (the generators' `--check` hold). The
  distribution now carries the default layouts page, `profiles/layout.md`, and its fixture, `layout.fixture.json`: the
  `by-kind` and `around` methods `OWLayout` implements, written out step by step, with 17 `by-kind` cases and 10
  `around` (five and three more than before), and `unplaced`, the reading of which elements a saved layout map does
  not place (15 cases; not implemented here). `tests/test_layout.cpp` now reads the distribution's fixture from the
  vendored folder in place of the npm SDK's `by-kind.json`, and `codegen/generate_layout.py` makes the anchor table
  from it; every case passes and no method changes. The plugin holds no layout literal. The map-space page's rule 8
  names the layouts page as the page of the method words, reads a method word whole, and says reading or drawing a
  layout map writes nothing.
- Schema pin to `v0.34.1-dist.131` (`0dc4ab7`): canonical `00.34.01` unchanged; no schema file, `schema.json` or
  `views.json` moved, and the generated files moved in their stamp only (the generators' `--check` hold). The room
  page defines its fold exactly (simple case folding by the C and S rows of CaseFolding.txt 15.1, never lower-casing or
  full folding), which the core's one fold already is, and the room and message pages say a value that is not an
  object is no element: every reader answers for it as for a body that is not a message, and none fails, which
  `OWLens::IsRoomElement` and every `OWMessage` reader already did. The fixtures gain cases: room 10 (48, 21 in the
  room), message 17 (120), lens 7 (242, resolve 141), calendar 1 (78, 35 calendars, 229 steps); the core's tests
  follow. The plugin's literals (`OnlyWorlds.Messages.Fixture`'s 103 carried, `OnlyWorlds.Lens.Fixture`'s 174 carried) are not
  moved here: they wait for its build. The import-map page reads the room page's fold instead of copying it.
- Schema pin to `v0.34.1-dist.130` (`f8c5ce8`): canonical `00.34.01` unchanged; no schema file, `schema.json` or
  `views.json` moved, and the generated files moved in their stamp only (the generators' `--check` hold). The message
  page says the order a reader asks in: whether a body is a message first, then whether it was served without a
  credential, so a body that is not a message answers false from `OWMessage::HasUnseenRecipients` (and
  `UOWMessages::HasUnseenRecipients`, `No`) whatever the key. Its fixture gains that case,
  `keyless-non-message-is-not-unseen` (103 in all), which both already answered; no reader changes. The message
  fixture's count moves in the core's test (103, `everyone` 4) and the plugin's (`OnlyWorlds.Messages.Fixture`, 103
  carried). The report page names its readers of lines.
- Schema pin to `v0.34.1-dist.129` (`8796c07`): canonical `00.34.01` unchanged; no schema file, `schema.json` or
  `views.json` moved, and the generated files moved in their stamp only (the four generators' `--check` hold). The
  report page gains rule 10, a line of a report's `consequences` read the same in every reader, and its second
  fixture, `profiles/report-lines.fixture.json` (101 cases and 16 texts), which the core's tests read from the vendored
  folder (the `### Added` entry for `OWReport::ReadLine` builds it here). No fixture count moves in the core or the
  plugin: no test counts the dist's files, and the plugin reads no report fixture.
- Schema pin to `v0.34.1-dist.128` (`7ffb61c`): canonical `00.34.01` unchanged; no schema file, `schema.json` or
  `views.json` moved, and the generated files moved in their stamp only (the four generators' `--check` hold). A
  multi-link names each element once: a reader served a list that names one element twice reads it once, in its first
  place, on the lens, landing and message pages (the entries below build it here). The address page adds a find-all
  with a new kind of case, `prose-all`. The folder spec is at 0.3.24 (the vendored folder check's `FORMAT_VERSION`);
  this SDK stamps no `format_version`. The spine fixture's new case has no reader here. The core tests' fixture pins
  and counts follow: address 218 (two `prose-all`), landing 33 (its doubled-target case now one edge), lens 235
  (resolve 134, graph 56), message 102 (two `recipients`, twelve kinds); the plugin's automation tests carry the same
  counts (address 218, lens 174 carried and 61 left to the graph, graph 56, message 102).
- `OWGraph::WorldGraph` (and the plugin's `UOWGraph`, which reads through it) reads each element of a list once
  (serial 128): a schema multi-link, `x_lens_leads_to` or `x_spine_depends_on` that names one target twice is one
  edge, in its first place, and a repeat to a target that is not a node is counted once in `edges_cut`. An edge's
  `index` is still its place in the list as served. Ids are compared as written. `OWLanding` reads the graph it is
  given, so a doubled target is one edge there too. The lens fixture's case 143 and the new graph case pass.
- `OWMessage::RecipientsOf` (and the plugin's `UOWMessages::RecipientsOf`, which passes its list through) answers each
  recipient once, and only for a message (serial 128): a `characters` list that names one Character twice gives that
  Character once, in its first place, ids compared as written; a body that is not a message (`IsMessage`: a Story, a
  Narrative with no supertype, a body with no pair) now has none, where before any body but a Note gave its list. The
  message fixture's two `recipients` cases run in the core and the plugin. The suite's own recipients vector
  (`tests/data/message-beside-the-fixture.json`, npm 4.102.4's answer, a repeat kept) now wants the repeat once.
- `OWMessage::IsAddressedTo`, `IsToEveryone` and `HasUnseenRecipients` (and the plugin's `UOWMessages` calls that pass
  through them) answer only for a message (serial 128, the message page's own reader gating all four on the pair): a
  body that is not a message is addressed to nobody, is never to everyone, and has no unseen recipients, false keyless
  or not; before, any body but a Note was read as a message, so `UnreadFor` never counts one unread now either. A Note
  reads as before.
- Schema pin to `v0.34.1-dist.127` (`f50c526`): canonical `00.34.01` unchanged; no schema file or `schema.json`
  moved, and the generated files moved in their stamp only (the four generators' `--check` hold). The address page
  adds a start rule for an address found in prose (the entry below builds it here); its prose note now says a reader
  that indexes by UTF-8 bytes converts the code point `index` to its own, which the core's fixture loop does (the entry
  below). `views.json`'s banners sentence and its fixture's ten new cases have no reader here (no views reader in this
  SDK). The map-space page says what the layout mark means (a Map that is a drawing of its elements) and who writes it
  (rule 12): this SDK writes no `x_layout`, and the three new layout cases pass unchanged. The checks fixture's three
  presence cases and the spine fixture's one have no reader here. The core tests' fixture pins and counts follow:
  address 216 (76 prose), map-space 29 layout cases; the plugin's address automation test carries the same counts (216
  and 76 prose).
- Schema pin to `v0.34.1-dist.126` (`86e2ff4`): canonical `00.34.01` unchanged; no schema file, `schema.json` or
  `views.json` moved, and the generated files moved in their stamp only (the four generators' `--check` hold). The
  room, charter, review and checks pages read a mark by one presence: null, a blank string, an empty list and an empty
  object are absent (the entry below builds it here). The map-space page reads a link whose value is an empty string
  as no link, as an empty id is no id: this core already read every link and id so, and the fixture's seven new cases
  pass unchanged. The address page gains four prose cases, skipped by name as serial 123's are (no finder of an address
  in prose). The core tests' fixture pins and counts follow: address 201 (61 prose), charter 41, map-space 39 cases and
  26 layout cases (a second case names its Map by `map_index`), room 38 (18 in the room); the plugin's address and
  charter automation tests carry the same counts (201 and 61 prose; 6 element and 35 charter cases).
- **A room or charter mark that is an empty list or an empty object is no mark** (serial 126). `OWLens::HasMark`
  reads `x_room_of` and `x_charter_of` as the review mark was already read: null, a blank string, `[]` and `{}` are
  absent, since a compact reader leaves an empty list or object out and the same element must read the same in either
  served form. Everything that reads the two marks follows: `OWLens::IsRoomElement` and `IsReadingAid`,
  `OWCharter::IsCharterElement` and the charter packet, the lens and the graph, the openers' marks, `OWReport`'s
  report and board entry, and the plugin's `UOWLens::IsRoomElement`, `IsReadingAid` and `UOWCharter::IsCharterElement`.
  `OWLens::IsProposed` reads the review mark through the same `HasMark`, its own empty check folded into it (no reading
  moves there). A list or object with something in it, a number and `false` are still marks. The room fixture's
  `mark-empty-list` and `mark-empty-object` and the charter fixture's two empty-mark cases pass, and
  `room_both_marks_one_presence` holds both marks to the same eleven shapes.
- Schema pin to `v0.34.1-dist.124` (`094107b`): canonical `00.34.00` moves to `00.34.01`, the first canonical move
  since serial 103 (this SDK spells the canonical version nowhere outside the vendored dist, so no constant moves).
  One description moved and no field: Map's `hierarchy` orders the maps that stand side by side (floors, decks,
  layers), the maps with the same `parent_map`, without one the maps of the same `location`, without either the maps
  of the world itself; lower is deeper or earlier, and nesting is said by `parent_map` and `location`, not by the
  number (`FOWMap`'s field comment follows). No fixture or reader moved; the generated files moved in their stamp
  only, and the four generators' `--check` hold.
- **One time grammar: a record's `played_at` is read by the message profile's grammar.** `OWRecord::MarkOf` and
  `OWRecord::InstantOf` now read `played_at` through `OWMessage::TimeKey`, the grammar the message, lens, report and
  charter readers already order by, in place of a grammar of their own. A lowercase `t` or `z` (`2026-11-01t00:30:00z`),
  an offset (`2026-11-01T01:30:00+01:00`, read as the instant it names) and a time with no offset (read as UTC) are now
  marks; a time without its seconds (`2026-11-01T00:30Z`) is no longer one. Year `0000` reads, as the message grammar
  reads it (before the first instant of 0001, so `InstantOf` is negative there). `RecordsOf` still orders newest first
  by the instant to the millisecond, a fraction truncated past three digits, a tie by the Event's id. A game that wrote
  `played_at` without seconds writes them now: such a mark is no longer read. The record fixture at dist.123 holds
  the grammar (the pin below); four of its cases at dist.122 held the old one.
- **One clock per lens: an element's clock is the newest of its three readable stamps.** `OWLens::Resolve` reads one
  clock per element, the newest of its `updated_at`, `server_updated_at` and `local_updated_at` that read as a time
  (a folder's element carries the last two), decided element by element; a value that cannot be read is ignored.
  Rule 5's order past the anchors (the schema's type order, newest first, then by id) and `changed_within` both read
  it. Rule 5 read `updated_at` alone before, so one reading could cut an element `stale` by a folder stamp and rank
  it by an `updated_at` the cut had not used, and an element stamped only by a folder sorted as undated.
  `changed_within` read a folder element's newer folder stamp before, else `updated_at`; it now moves where
  `updated_at` is newer than both folder stamps (a wire stamp newer than a local edit wins) or a folder stamp cannot
  be read. The budget keeps the newest, and an element edited locally yesterday is newer than one the server stamped
  last week. An element with no readable clock still comes last of its type and is never cut `stale`; on the wire,
  where an element carries `updated_at` alone, nothing moves.
- **The read mark's tie goes to the higher id.** `OWMessage::ReadMarkOf` reads the message profile's sentence: a lone
  mark is the mark. Among several, the newest readable `updated_at` wins; one that cannot be read never beats one that
  can; among equal instants, or when none can be read, the higher id (code point, as written) is the mark. Before, the
  first in the list won both ties. An instant written two ways (`10:00:00Z` and `11:00:00+01:00`) is the same instant,
  so it ties too. The answer no longer depends on the order the server lists the Relations in, and matches the
  Charter's newest pick, which already broke its ties by the higher id. The three readings beside the message fixture
  that held the old ties (`tests/data/message-beside-the-fixture.json`: two marks written at the same time, two equal
  once the fraction is cut at its sixth digit, and two that cannot be read) now want the higher id.
- Schema pin to `v0.34.0-dist.123` (canonical `00.34.00` unchanged; no schema file or `schema.json` moved). The
  record, lens and message pages rule the three moves above: one time grammar, one clock per lens, and the read
  mark's ties. The fixtures gain cases: `profiles/record.fixture.json` eight, three of dist.122's gone with the old
  grammar (46; of the four dist.122 cases that held the old grammar, three read as wanted under their names and
  `no-mark-played-offset` is gone, its Event now written with no colon in the offset), `profiles/lens.fixture.json`
  eleven `resolve` and one `graph` (233), `profiles/message.fixture.json` seven `mark` (100),
  `profiles/strand.fixture.json` one with its world (27, 24 worlds: a mark naming its story in upper case is no
  strand); every one of these reads as wanted here. The address page rules an address found in prose (where it ends,
  and the run after `/w/` read whole) and `profiles/address.fixture.json` gains fifty-seven `prose` cases (197): they
  are a finder's, and this SDK has none (`OWAddress::Parse` reads one string whole), so the tests check the half `Parse` owns (where a case names an address, the line holds it at the index and `Parse`
  reads it whole as the case's reading) and then skip each case by name, counted.
  The checks fixture gains two rules and two cases on `one_of` over a list; this SDK has no checks reader. The
  core's and the plugin's fixture tests moved their sha256 and counts. The generated files changed in their stamp
  lines only.
- **A Charter's skill ids match an Object's own id as written.** `OWCharter::CharterOf` still finds an id in the
  Charter's text in either case and takes it in lowercase, but now matches it against the ids of the Objects the
  reader sees as they are written, where it lowercased those too. So an Object whose own id is held in upper case is
  not the Object a lowercase id in the text names, and is no longer kept; an id named in upper case in the text still
  names the Object held in lowercase, and a kept skill is always the Object's own id. This follows the address
  profile's rule for the same id: an id is read in either case only at an address and in a text, and what it is then
  matched against is read as written, as every other reader of the core already reads ids.
- **An element held in upper case has a menu of no rows, not a refusal.** `OWOpeners::OpenersFor` and
  `OpenersForJson` given an element whose own id differs from the address's only by case (held as `0199C3A1-…`, the
  address naming `0199c3a1-…`) answer ok with no rows: no address can name such an element, so no door opens it, and
  that is not a caller's mistake (a surface still draws its mark). An id that differs past case is still refused
  ("its id differs"), and the empty answer comes only after every other check, so a tools row that is not one is
  refused for such an element too. On Blueprints, `UOWOpeners::OpenersFor` on a world element held in upper case
  answers true with no rows. Parity with the TypeScript SDK 4.161.0 and the Python package 0.122.0: the shared
  openers fixture is re-vendored (111 cases, sha256 `8af6f6da…`), its `skips-id-case-held-upper` wanting no rows.
- **The openers' check reads the given element's own id as written.** `OWOpeners::OpenersFor` with an
  `OWOpenersOptions` element still reads the address's id in either case and takes it in lowercase, but now compares
  the element's own `id` to it as written, where it lowercased that too. An element held in upper case is not the
  element the address names, whatever the address's case, and is refused ("its id differs"); an element held in
  lowercase is the element of an address in either case. The same rule for the same id as the Charter's skill ids
  above. The shared openers fixture is re-vendored at 111 cases (sha256 `ac14435b…`): its old id-case case is now
  two, an element held in upper case under a lowercase address (refused) and a lowercase element under an upper-case
  address (the rows); the plugin's Blueprint path carries neither, as it carries no element as served.

- **`OWBulkSlot::id` is `std::optional<std::string>`** (breaking for C++ callers): a string, or `nullopt` when the slot
  answers none (a failure before the item was identified), as the API document types it and the TypeScript and Unity
  SDKs read it; it read `""` before. The Blueprint `FOWBulkSlot.Id` stays an `FString`, empty for none, as its
  timestamps are.
- Folder format 0.3.22 (a draft world, one no host holds yet, conforms as any other folder; a writer adds no `world`
  to an element file and a reader gives one no meaning). **`OWWorld::WriteFolder` and `OWWorld::Pack` now refuse a
  world they would write with no id**: a `world.json` whose `id` is not a non-empty string, or a new or edited
  element with no id. `WriteFolder` returns false and writes nothing, `Pack` answers an `OWPacked` that is not ok,
  and the new `OWWorld::WriteRefusal()` says why (also `WriteFolder`'s `error`). Before, `WriteFolder` wrote such a
  `world.json` (0 bytes, or an object with no id) and dropped an id-less new element with a line in `errors` while
  reporting success, and `Pack` packed the world without it. A writer mints no id: the caller sets `world.json`'s
  (`SetInfo("id", ...)`; a draft world's id is the tool's own until a host gives one) and each element's. No writer
  here adds a `world` key; this core's writers stamp no `format_version`, so there is no version to move.

- A signed-out visitor sees the tools that need an account. `OWOpeners::OpenersFor` and `OpenersForJson` with the
  `public` audience give a row for a tool whose `open.needs` is `account`, with the new word "Needs an account"
  (`OWOpeners::NeedsAnAccount`), whatever `signed_in` and `browser` say; before, the public saw no such row. The href
  stays in the row; a menu draws it as one that opens nothing. A tool that needs the device is still not there for
  the public. The word comes after "You are here" and "Needs a connection", before every other word. On Blueprints,
  `UOWOpeners` gives the public Atlas and Lantern so worded (`FOWOpener::State`), each `Href` kept, as it gives a row
  that needs a connection. Parity with the TypeScript SDK 4.130.0 and the Python package 0.105.0: the shared openers
  fixture at 92 cases.
- Tests only: the shared openers fixture's 24 type refusals each name their kind beside the key: `unknown_key` (a key
  the object does not take, refused by name) or `bad_value` (a key it takes whose value it refuses, a missing one
  included). `tests/test_openers.cpp` tells the two apart by the core's own words ("unknown key 'k'"), so a reader
  that refuses a known key as unknown, or the other way round, now fails the case where before the name alone passed
  it. Still 92 cases, the same bytes as the TypeScript SDK's (`85ef7dd`) and the Python package's (`b1a4a45`);
  nothing shipped changes.
- `OWTools` repinned at the tools list's `f10afdc` (tools.json sha256 `ff5e7c67…`), the list the TypeScript SDK 4.131.0
  bakes and the Python package pins: one new row, Tactical Tangle (`tangle`, listed, the API door only), with no
  `open`, so the Open with menu offers it nowhere. No other row changed.
- `OWTools` repinned at the tools list's `60a590e` (tools.json sha256 `e9e8ad9d…`), the list the TypeScript SDK 4.132.1
  bakes and the Python package 0.106.1 pins: Tactical Tangle opens a world or a Character. Its row gains a world door
  and an element door (`needs` `account`, `element_types` `["character"]`, skipping rooms, hidden and proposed
  elements), so the Open with menu offers it on a world's menu and on a Character's, and on no other type. Atlas,
  Lantern and Little Lens gain `element_types: null` in the list (the list's `d0e52c4`), which bakes as before: no menu
  of theirs changes. `generate_tools.py` bakes a list of type words. On Blueprints, a Character's menu and the world's
  have five rows where they had four.
- `OWMapSpace::WholeOf` reads a number written with a fraction or an exponent as whole only up to 2^53 - 1 (a double
  holds whole numbers exactly that far; past it the parse may have rounded it), where before it read any integral
  double within int64 as whole: `9007199254740993.0` read as 9007199254740992, and `-9223372036854775809.0` as int64's
  least. An integer literal is still read exactly within int64. Parity with the TypeScript SDK 4.129.2 (a reader's
  integer range is the range it holds exactly), its test vector ported.
- Schema pin to `v0.34.0-dist.122` (canonical `00.34.00` unchanged; no schema file or `schema.json` moved). The
  address profile rules the same id: inside a world two ids are the same when they are written the same, an id is
  read in either case and taken in lowercase only at an address and in a text a page says is searched for ids, and
  what it is then matched against is read as written. The two moves above (a Charter's skill ids, the openers'
  check) are this SDK's part of it. The pages that order by a time read `created_at` and `updated_at` as the message
  profile reads one, and refusal 9 of the address page says the `lens` key is compared as written. The fixtures gain
  cases: `profiles/address.fixture.json` three (140), `profiles/charter.fixture.json` seven (38),
  `profiles/lens.fixture.json` one (221), `profiles/record.fixture.json` one (41), `profiles/report.fixture.json` two
  (29 thread cases); every case reads as wanted here. Against the code before the two moves, one answer moves: the
  charter case whose skill Object is held in upper case kept that Object (lowercased) and now keeps it not. The checks
  fixture gains a rule and two cases, `views.json` one clause on the conversation layout and the folder lint a
  warning for an id not lowercase in the form; this SDK has no reader of the three. The core's and the plugin's
  fixture tests moved their sha256 and counts. The generated files changed in their stamp lines only.
- Schema pin to `v0.34.0-dist.121` (canonical `00.34.00` unchanged; no schema file, `schema.json` or walk reader
  moved, and no answer of a reader moves). The message profile gives the one form a `created_at` is read in (a time
  with no offset is UTC, every part in its range, a year any four digits, a fraction counted to its sixth digit), and
  `profiles/message.fixture.json` gains five `unread` cases (93). The report profile's rule 9 says a parent that is no
  string is no parent, a padded one is read as written, one id given twice keeps the first, and reports that name each
  other in a ring are each grouped and linted; `profiles/report.fixture.json` gains seven thread cases (27).
  `OWMessage` and `OWReport::ThreadsOf` answer every new case as they stood; the core's and the plugin's fixture tests
  moved their counts. The generated files changed in their stamp lines only.
- Schema pin to `v0.34.0-dist.120` (canonical `00.34.00` unchanged; no schema file, `schema.json` or walk reader
  moved, and no answer of a reader moves). The report profile gains `parent_narrative` in its table, a section on a
  report that continues earlier work (it names the first report of that work, never the one before it), and rule 9,
  threads: a reader that groups reports groups them by `parent_narrative` as written, a report's thread in the
  message profile's `created_at` order, a board entry's group the reports of the talks under it. Its first fixture,
  `profiles/report.fixture.json` (20 cases), is vendored here. The views fixture's two quotes of the report page
  moved one line down with the new row (lines 22 and 24); this SDK has no reader of that fixture. The generated
  files changed in their stamp lines only.
- Schema pin to `v0.34.0-dist.119` (canonical `00.34.00` unchanged; no schema file, `schema.json` or walk reader
  moved, and no answer of a reader moves). The map-space page gains rule 11 (a layout map is no candidate when a tool
  picks the Map that stands for the world's space, and a Pin or a Marker on one is a place in that drawing, never in
  the world) and its reading H says a row's id is a non-empty string, as `OWMapSpace` already read it. The fixture
  gains one map-space case (a layout map read as any Map, 35 in all) and two layout cases (a layout Map and its
  ground, neither with a `parent_map`, 23 in all), each answered by `MapSpaceOf` and `LayoutOf` as before; the
  map-space test's pinned sha256 of the fixture moved with the new bytes, the test asserts both counts and names the
  new cases, and a new test holds a Map row whose `id` is `""` as no layout map. The distribution's folder lint knows
  folder format 0.3.22 and gains no check. The generated files changed in their stamp lines only.
- Schema pin to `v0.34.0-dist.118` (canonical `00.34.00` unchanged; no schema file or walk moved). The views table's
  sentence rule and `conversation` layout each gain a closing clause (a tool that shows names only need show no
  sentence; a tool that shows one element and no thread draws it as a document), and the checks fixture gains two
  room-mark rules with eight cases; this core vendors both and has no views or checks reader, so nothing here reads
  them. The room page says a sitting's own mark holds the world's id and a sitting's winning spec is named in its
  `x_star`, and its fixture's note says the first; the pairs and cases are the same, so `OWLens` is unchanged, and the
  room test's pinned sha256 of the fixture moved with the new bytes. The generated files changed in their stamp lines
  only.
- Schema pin to `v0.34.0-dist.117` (canonical `00.34.00` unchanged; no schema file or walk moved). The views table's
  description says a tool's own words for a heading or a fold are its drawing, and its fixture gains a 46th case (a
  Pin's generic link with one key holding and the other White_Space alone holds nothing). This core vendors both and
  has no views reader yet, so nothing here reads them. The generated files changed in their stamp lines only.
- Schema pin to `v0.34.0-dist.116` (canonical `00.34.00` unchanged; no schema file, fixture or walk moved). The review
  page says who a mark's `by` names: the writer's own word, a claim, read as stored and never trimmed (White_Space
  alone, or a value that is not a string, names nobody), shown as the mark's word and in a name's place only where the
  platform resolves it. This core reads the review marks by presence and reads no mark's `by`, so no reader moved. The
  review cases follow the TypeScript SDK 4.155.0 (one row renamed, two added, 31 in all; every answer here is presence
  and unchanged). The generated files changed in their stamp lines only.
- Schema pin to `v0.34.0-dist.115` (canonical `00.34.00` unchanged, no schema file moved). A lens's `first_line` row
  now carries as `description` the first line, the description split at every carriage return and every line feed
  (no other character breaks a line), that holds something after trimming White_Space, as stored with its own spaces;
  a description with no such line, or one that is not a string, gives no `description`. Before, `OWLens::Resolve`'s
  row carried everything up to the first line break, so a description opening with one gave `""` and one of
  White_Space alone was carried. The lens fixture's ten new cases pass (220 in all); built to the profile's words and
  the fixture, since no package had published a reader of the rule at this serial. The charter page's empty mark
  (settled) and a Domain's sentence (trimmed, cut at the first line break, trimmed again) are how `OWCharter` already
  read them; the charter fixture's four new cases pass (31 in all). `views.json` is version 3 (a generic link, a Pin's
  `element`, is one field of the drawing order, read by its two keys) with a fixture of 45 cases; both vendored, still
  with no reader here. The report page's keeper report in one write and its reporter by `created_by`, the packet
  page's optional producer `version`, and the folder lint's review warnings bind readers this SDK has none of. The
  generated files moved their stamp lines only; the lens and charter tests pin the fixtures' new sha256.
- Schema pin to `v0.34.0-dist.114` (canonical `00.34.00` unchanged, no schema file moved). A lens's short rows
  (`show` `first_line` or `name`) now carry `supertype` and `subtype`, each only where the body the reader is served
  holds it as a string with something left after trimming White_Space, as stored (never trimmed): `OWLens::Resolve`'s
  rows do, and the lens fixture's nine new cases pass (210 in all). Parity with the TypeScript SDK 4.151.0. The review
  page's new rule 5 (an object holding a key is a mark, whatever its keys) is how `OWLens::IsProposed` already read
  it; npm's two vectors join the review cases. The report page's rule 8 (a `consequences` line may stand for a change
  made to many, with no address) binds a reader of report lines, which this SDK has none of. `views.json` is version
  2 (the order a page draws its fields in) with a fixture of 41 cases; both vendored, still with no reader here. The
  lens page's `lenses_from` gains `none`, which the client hands on as served. The generated files moved their stamp
  lines only; the lens and room tests pin the fixtures' new sha256.
- Schema pin to `v0.34.0-dist.113` (canonical `00.34.00` unchanged, no schema file moved). The serial adds two
  presentation files at the distribution's root, `views.json` (how a report, a charter, a message and a line in a
  room are shown: the one sentence, what leads, what folds, the layout, the marks at a page's head) and its fixture,
  `views.fixture.json`. This SDK vendors both and has no reader of them yet: a kind is drawn as its type is. The room
  page now says the order of its pairs carries no meaning (no pair or case moved; the tests still hold the fixture's
  order, which is stricter than the page), and two texts changed in words only (the report page's example, one
  checks fixture case's description). The generated files moved their stamp lines only; the room test pins the
  fixture's new sha256.
- Schema pin to `v0.34.0-dist.112` (canonical `00.34.00` unchanged, no schema file moved). A report is a room element:
  `OWLens::RoomPairs()` holds the room profile's tenth pair, `narrative/report`, third in the fixture's order, so
  `OWLens::IsRoomElement` (and the plugin's `UOWLens::IsRoomElement`) answers true for a Narrative with supertype
  `Report` that carries `x_room_of`, a lore view leaves it out and a lens's `types` may name it; without the mark it
  stays lore. The room fixture's three new cases pass (35 in all, 17 in the room) and the lens fixture's `room_pairs`
  is held to the pairs in the new order. The new report profile's key `x_report_answers` and the packet profile's new
  optional `x_packet_for` have no reader here (none in the TypeScript SDK or the Python package either);
  `LensesInUse`'s null membership is a folder world, as the lens page now says, its behaviour unchanged. The
  generated files moved their stamp lines only; the room and lens tests pin the fixtures' new sha256.
- Schema pin to `v0.34.0-dist.111` (canonical `00.34.00` unchanged, no schema file moved). Four more `layout_cases`
  (twenty-one: code point order, a repeated Pin id, a Pin row and a Map row without a string id), the page's sentence
  that a Map row without a string id is no Map, and a case that names the Map it reads by `map_index` (positions in
  its elements) when the row has no id; the map-space test reads every row a case names. `LayoutOf` needed no change.
  The generated stamps moved, and the map-space test pins the new fixture's sha256.
- Schema pin to `v0.34.0-dist.110` (canonical `00.34.00` unchanged, no schema file moved). The map-space profile
  gains its layout keys, rules 8 to 10 (`x_layout` on a Map, its ground, `x_hand` on a Pin), and a second, small
  reading of one Map, with seventeen `layout_cases` beside the fixture's `cases`, which keep their 34 entries
  unchanged. The generated stamps moved, and the map-space test pins the new fixture's sha256.
- Schema pin to `v0.34.0-dist.109` (canonical `00.34.00` unchanged). The calendar profile's refusal list now says an
  era's `year_base` is refused when it is "present and not 0 or 1", as its field table always did, and its fixture
  gains `refuse-year-base-five` (77 cases, 43 refusals). `OWCalendar` refused it already; no code change. The
  generated stamps moved, and the calendar test pins the new fixture's sha256 and counts.
- Schema pin to `v0.34.0-dist.108` (canonical `00.34.00` unchanged; descriptions only, canonical PR 20: no field, type,
  link, wire, fixture or walk change). Seventeen time-field descriptions on thirteen types say one thing, "in the
  world's time unit (World `time_basic_unit`)"; `Event.constructs` reads "concepts, systems or built entities";
  `Map.hierarchy` reads "an integer to order or group the maps that share a parent; how a tool reads it is the tool's
  own". `OWModels.h` carries those 19 descriptions in its field comments; the other generated files moved their stamp
  lines only.
- Schema pin to `v0.34.0-dist.107` (canonical `00.34.00` unchanged: no model, wire, fixture or walk change). Two
  profile pages' prose: the charter page names its `open` as the World's `public_read` (the standard's field: read
  from world.json in a folder, from the world GET over the API; the fixture's `open` is the same thing), and the
  map-space page says a reader's integer range is what it holds exactly. `OWCharter::CharterOf`'s `open` key and
  `UOWCharter::CharterOf` and `DomainsOf`'s `bOpen` say so in their doc comments; no code changed. `OWMapSpace` already
  reads that way (an integer literal exactly within int64; a fraction or an exponent whole only to 2^53 - 1). Parity
  with the TypeScript SDK 4.132.2 and the Python package 0.106.2.
- Schema pin to `v0.34.0-dist.106` (canonical `00.34.00` unchanged: no model or wire change). The map-space page
  rules readings I to K and four sentences from what the engine ports found; its fixture moves from 24 cases to 34.
- `OWMapSpace::MapSpaceOf` reads two rows of one type with one id as the last one served for Markers and Pins too, as
  it already read Maps and Zones (schema-dist serial 106, reading I), even when the last reads less: a placed Marker
  followed by an unplaced one with its id counts `no_point`, a Pin followed by one naming no served Map counts
  `no_map`. Before, every Marker and Pin row was read, as the TypeScript SDK 4.129.0 reads them (the Python package
  0.104.0 kept one Pin per id, every Marker row). Parity with the TypeScript SDK 4.129.1's `mapSpace` and the Python
  package 0.104.1's `map_space`, both at serial 106. `OWMapSpace::WholeOf` reads an integer literal past int64 as not
  whole (the page's platform range), where one just below int64's least read as that least. Unchanged, now the page's
  own words: a frame measured from placed points only, a `z` that is not whole as 0, a Zone with no placed Marker
  counted `no_markers`, a Pin with neither a served Map nor a point counted once as `no_map` (J), and `type` and
  `shape` read case-exactly (K).
- Schema pin to `v0.34.0-dist.105` (canonical `00.34.00` unchanged: no model or wire change). The new map-space
  profile and its fixture (`OWMapSpace`, above), and the landing page's door sentence, words only: any door may serve
  the answer, and a key beside the five is the door's own. `OWLanding::LandingOf` is unchanged; its 33 cases pass.
- Schema pin to `v0.34.0-dist.104` (canonical `00.34.00` unchanged: no model or wire change). The lens profile gains
  the graph's `reading_aids` flag (above; the lens fixture at 201 cases, 54 of them graph cases), and the landing
  profile rules `orphan` and `near_orphan` by its own degree (a link to itself once, each place in a list once) and
  reads a `heads` too large to hold as the largest (its fixture at 33 cases). `OWLanding::LandingOf` already read both
  ways; its three new cases pass with no reader change.
- Parity with the TypeScript SDK 4.123.2: `OWOpeners::OpenersFor` and `OpenersForJson` refuse a tools row whose
  `open.world` or `open.element` link does not begin with its scheme, or whose scheme (in any case) is `javascript:`,
  `data:`, `vbscript:`, `file:`, `blob:` or `about:`, a link that opens no app. The refusal is the reader's own for a
  malformed row: no rows, and a message naming the row and the key. A missing or null link is still none. The shared
  openers fixture is at 61 cases.
- Parity with the TypeScript SDK 4.123.3: `OWClient`'s `Get`, `List` and `ListAll` refuse, before sending anything, a
  value that is not one path segment. The type must be a lower-case word (letters, digits, `_`); the id must be
  letters, digits, `_`, `.` and `-`, and must not start with a dot or a dash. The API decodes an escaped slash before
  it routes, so escaping alone could not keep an id like `abc/hidden` on its own route. The refusal is the client's
  own for a bad argument, an `OWApiError` of kind `Refused` naming the value (`id "abc/hidden" is not one path
  segment. Nothing was sent.`). A value that passes is still escaped.
- The shared openers fixture is re-vendored at 65 cases, in parity with the TypeScript SDK: one refused case for each
  scheme that opens no app (`vbscript:`, `file:`, `blob:`, `about:` beside `javascript:` and `data:`), so a reader that
  forgot one of the six no longer passes. No reader changed; the six were already refused.
- `OWTools::All()` carries Little Lens, in parity with the TypeScript SDK 4.123.5. The tools list is repinned at `a1573ac`
  (from `86208c8`): Little Lens, a world as a web of its elements and links, read only, is a listed row, so
  `OWOpeners::OpenersFor` offers it in the Open with menu for a world and for an element, to anyone (it needs no account).
  No type or function changed.

- A generated struct's integer is two members, `bool bHas<Field>` and `int64 <Field>` (`false` and `0` for null or a
  missing key), not a `TOptional<int64>`: the editor gave a `TOptional` member no pin on a Break or a Make node, so a
  graph could not read a single integer or date and a Make left them unset. C++ callers change: `C.BirthDate.IsSet()` is
  `C.bHasBirthDate`, `C.BirthDate.GetValue()` is `C.BirthDate`. Every integer of Sikelia's and Moppetopia's elements
  reads as before (the two readings written out and compared byte for byte); `codegen/generate_models.py` refuses a
  struct whose members would share a name.

- The Open with menu's own site row says "You are here" when the surface's `tool` is `onlyworlds` (the site itself),
  where before it said "Needs a connection" offline or nothing. Parity with the TypeScript SDK 4.123.0, the shared
  openers fixture re-vendored at 57 cases.
- Schema pin to `v0.34.0-dist.103` (canonical `00.34.00`): Location gains `vehicle`, a single link to the Object the
  place is the inside of (a ship, a train, a walking city). The generated `FOWLocation` gains `Vehicle` (an `FString`,
  the Object's id), and the core's field table gains it, so the lens reader hops through it and the graph draws it as
  an edge. The serial also brings the landing profile (`profiles/landing.md`, 30 cases), degree and out-degree defined
  on the lens page (the lens fixture at 196 cases, a new `degree` kind) and seven new readings in the record profile
  (its fixture at 40 cases).
- `OWRecord::RecordsOf` reads a run or a story as proposed exactly when the review profile's `proposedMarkOf` does:
  an `x_review_proposed` object with a key. An empty mark (`{}`, `""`, `[]`) is settled, so the run and its stories
  are read, where before any value but null held them back; a value that is not an object is settled too. The record
  profile at serial 103, parity with the TypeScript SDK and the Python package. The serial's other record readings
  (`played_at`'s upper-case `T` and `Z`, ASCII digits, an optional fraction; ties and stories by code point; an Event
  or a Narrative whose id is not a string never read; a name that is not a string read as `""`) this reader already
  kept; the fixture's 40 cases pass.
- Schema pin to `v0.33.0-dist.102`: the record profile, new (`profiles/record.md` and its fixture, 32 cases): one
  run of a game kept in the world its Characters live in, an Event marked by `x_record`, a Character's records read
  from the Event's `characters` and the stories' `protagonist` or `narrator`. The strand profile's ruled line moved
  one line, no rule with it; no schema change; the generated headers move with the serial.
- Schema pin to `v0.33.0-dist.101`: the strand profile's Where it shows says what a reader draws. An empty slot as
  the next thing to make is a writer's rule; a surface that only reads may draw the filled slots alone, and still
  shows a half-built strand as the strand. No fixture, schema or reader rule moved; the generated headers move
  with the serial.
- Schema pin to schema-dist serial 100: the strand on the front door. The strand profile's rule 2 says the server's
  front door (`GET /me` and an agent's join reply) serves `reading_aids.strand`, the six slots of the strand as that
  key reads the world, six null slots when the world has none or its story is out of the key's view; the charter
  profile's rule 2 orders the aids the Charter, the Guide, the Domains, then the strand. No fixture or schema file
  moved; the generated stamp lines move with the tag.
- Schema pin to schema-dist serial 99: the strand profile's mark relaxed (only the story's id required; the event
  and the place null or absent read as unset, any other value there no mark) and its readings for a non-list
  multi-link, a nameless slot and the public rung, nine new cases (26). `OWStrand::StrandOf` already answered them so.
- Schema pin to schema-dist serial 98: the strand profile, new (`profiles/strand.md` and its fixture, 17 cases): one
  story in a world in miniature, named on the World by `x_strand`'s three ids and read through four existing links.
  No schema file moved; the generated stamp lines move with the tag, the presentation table's too (its stamp had
  stayed at serial 91, so its drift check failed; the table itself is unchanged).
- Schema pin to schema-dist serial 97: the address profile's four format cases on an empty string, one per part (an
  empty world, type, id or lens refuses by that part's own reason; only null or a missing key is absent), which
  `OWAddress` already answered so.
- Schema pin to schema-dist serial 96: two graph cases on a guest's own hidden creation (out of an unlensed graph with
  no count and no counted cut edge; a node of a lensed graph that keeps it, marked hidden, its edge to an element the
  lens never reached `outside_lens`), which `OWGraph::WorldGraph` already answered so.
- Schema pin to schema-dist serial 95: five new cases across the charter, lens and message fixtures, and `pairs.json`
  beside `presentation.json` (vendored with the rest; no reader for it here yet). `OWMessage::ReadMarkOf` takes
  `keyless`, as `IsToEveryone` does: a mark served without a credential is ignored, since the keyless public reader is
  served no `created_by` or `changed_by` on any body.
- Hidden beats `known_of`: a hidden element named in a guest's `known_of` that is not its own creation is not in that
  guest's view (`OWLens::Resolve`, `OWGraph::WorldGraph`, and the owner reading as that guest): no stub, no row, no
  node, no count and no mark; a link to it is left out of the guest's served lists, and the owner reading as the guest
  counts an edge to it `not_visible` and an anchor on it `anchor_not_visible`. A hidden id in a guest's `whole` stays
  its own creation, served whole and marked.
- Schema pin to schema-dist serial 92: a Zone leaves map space in the lens profile's graph. A Zone is content that
  gains spatial presence through its Markers, so `OWGraph::WorldGraph` carries Zones as nodes by default, for a
  public reader too; Map, Pin and Marker stay out until `map_space`.
- Schema pin to schema-dist serial 94: the charter, lens and names fixtures' twenty-four new cases (lens 186: 99
  resolve, 47 graph; names 29; charter 26). `OWLens::Resolve` reads an anchor list's empty or White_Space-only string
  as no id, so a lens holding only such strings is a filter; an anchor resolves by its field's type and the id while
  the cut counts each element once, so a kept element is never also cut; a served body carries `hidden: true` where
  the hidden mark keeps the element (the owner's body, and below the owner a guest's own creation, never a stub), and
  no `hidden` key otherwise, a stored `false` dropped. `OWCharter`'s Domain hubs leave out an element the reader does
  not see as the field's type, so a proposed Object is no hub, the owner's view included.
- Schema pin to schema-dist serial 93: the lens fixture carries a case for each of the readings below, nineteen new
  cases over a ninth world (171 in all: 86 resolve, 45 graph, 5 uses), and `profiles/lens.md` states each reading.
  The text_only keys case `keys-an-integral-float-is-refused-where-the-text-shows` is retired for
  `keys-an-integral-float-reads-whole`. Every case passes.

Readings `OWLens` first took from keel, ruled by the lens profile's owner on 2026-10-30 to the npm and Python
packages' reading (the fixture's cases for them came with serial 93):

- `show: first_line` cuts the description at its first CR or LF, and a row whose body has no description (or one that
  is not text) carries none: no `""` is written.
- Under rule 5's order an element with no `updated_at` sorts after every element of its type that has one, never
  as the reading's now; two without one by id. A budget cuts them first.
- `LensesInUse` reads each id once, in the order given, and drops `""`; the membership still wins whole.
- A whole float as an `x_lens` key value reads whole (`depth: 2.0` is 2, `budget: 7.0` is 7); only a fraction is
  refused. Serial 83's refusal of `7.0` where a reader can see the number's text is retired.
- The mail part keeps two messages with one `created_at` in the order of the world's list, as the message profile
  rules and `OWMessage::UnreadFor` reads a tie; they are no longer ordered by id first.

Two readings of `OWGraph`, ruled the same day to keel's reading:

- An edge's `index` is the target's place in the link list as keel serves that reader: a proposed id stays in every
  rung's list but the public's, so a contributor's index counts it (it is still no node).
- A node's `type` is the element's type as stored, never folded; its colour word and icon still come from the type it
  names.

### Fixed

- A writer never writes over a file it holds. A new element whose short name (section 3.2) and full-id name are both
  held, by an element or by a file the reader could not read, is refused: `WriteRefusal` names both paths, so
  `WriteFolder` and `Pack` write nothing, and `ToFiles` leaves the element out. Before, it took the full-id name over
  the file there. A `world.json` that could not be read (not UTF-8, cut short, a value after the value, not an
  object) is never written over either, even once the caller sets an id: `WriteRefusal` says why it could not be read,
  and `ToFiles` gives its bytes as read. Before, `SetInfo("id", …)`, as the no-id refusal advised, wrote a new
  `world.json` over the person's. Tests in `tests/test_held_files.cpp`, beside guards that pass on the code as it was:
  one JSON value and nothing after it at every reader (a folder, an `.owworld`, `world.json`, `RECORDS.json`, a
  client's and a join's answer), a new element taking its full id beside a held file, an element file that is not
  UTF-8 carried as its bytes through every write and pack, and a number past a double written as its text after an
  edit elsewhere in the element.

- The Blueprint charter structs carry the type the core serves: `FOWCharterLaw::Type` (`"law"`), `FOWCharterGuide::Type`
  and `FOWCharterDomain::Type` (`"construct"`), from `CharterOf`, `DomainsOf` and `ReadingAidsOf` (a packet served with
  no type reads the aid's own, as the core reads it). A reader handed the packet alone fetches an aid by its type.

- A contributor's `FOWLensReader::Whole` reaches the core: the hidden elements it made are in its view, whole and
  marked hidden, as the lens profile reads a contributor. Before, `Whole` was read only for a guest, so a contributor's
  own hidden creations were left out.

- The plugin's automation tests follow the vendored fixtures (schema-dist serial 145): the charter fixture's 6 element
  and 55 charter cases, the lens fixture's 185 lens and 66 graph and 5 degree cases (its co-builder cases among them),
  and the message fixture's 120 cases, of which 118 are carried. A body that is no object is asked by an id the world
  does not hold, which the door hands the core as the same nothing; the two cases left out are `SenderStatus` and
  `EditedBy` on such a body, since those nodes refuse an id no element holds. A front door's strand is compared as
  the core reads it, each slot's type the kind it holds.

- A game module's C++ links against the core. In the editor's build each module is its own DLL, and none of the core's
  classes, functions or constants was exported from the plugin's, so a module calling them (the README's first run
  among them) failed to link. Every declaration in `Core/Public` that has a definition out of line now carries
  `OW_API` (`Core/Public/OWApi.h`, 298 marks): exported from the plugin's module and imported by its dependents when
  `OnlyWorlds.Build.cs` builds them modular, empty in a monolithic build and in `build.cmd`. No engine header enters
  the core for it. `tools/check_exports.py` fails when a declaration that needs the mark lacks it (run with the drift
  checks). Held at the engine by the host's two C++ consumers, `OWFirstRun.cpp` and `OWNativeRead.cpp` (the
  console command `OnlyWorlds.NativeRead <world folder>`: `UOWWorld::Native()` and the core's calendar reader).
- `OWFrame::RootMap` (the frame test's scene and the host's `-OWFrame`) never takes a layout map as the root: among
  the Maps with no `parent_map` it skips any whose `x_layout` is an object with a non-empty string `method` (the
  map-space profile's rule 8, read through `OWMapSpace::LayoutOf`). A parentless layout map read after the ground
  (its file name sorting later, as `sikelia-layout--…` after `sikelia--…`) was taken as the map to draw. A world whose
  only Maps are layout maps has no root Map. Held by `OnlyWorlds.Frame.RootMapSkipsLayoutMaps`, which needs no renderer.
- `OWFrame::RootMap` puts a Pin on the root Map only when its `map` is the Map's id as written. `FString`'s `==`
  ignores case, so a Pin whose `map` spelled the Map's id in upper case was drawn on it, where the core's map-space
  reader on the same world compares exactly. Held by `OnlyWorlds.Frame.RootMapPinsByTheMapsIdAsWritten`. The Map's
  image is still found under `media/<map id>/base-image/` without case: that is a path, and a world's paths are one
  name whatever their case.
