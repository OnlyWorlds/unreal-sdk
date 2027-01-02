# OnlyWorlds SDK for Unreal

[OnlyWorlds](https://www.onlyworlds.com) is an open standard for world data: a world's characters, locations, events
and lore as elements of 22 types, linked by id, that any tool can read. This plugin brings such a world into your
Unreal game: written outside the engine, then read at run time over the onlyworlds.com API, or shipped with the game
as a folder.

It has two roads, and they give different things:

- **A world on disk** (a world folder, one `.owworld` file, or the file onlyworlds.com's "Export world" downloads):
  `OpenWorldFolder`, `OpenWorldFile` or `OpenWorldExport`, then
  `GetAll<Types>` (`GetAllCharacters`, …), gives every element as a Blueprint struct (`FOWCharacter`, …), with no
  server. This is the road for a Blueprint graph.
- **The onlyworlds.com API**: the client's Blueprint nodes (**ReadElement**, **ListElements**, the writes) answer each
  element as JSON text, and `<Type>FromJson` (`CharacterFromJson`, …) turns that text into the same struct a world on
  disk gives; in C++, `OWFromJson` does.

An Unreal Engine code plugin, with a struct for each of the 22 element types. It writes worlds back too, over the API
and on disk; a world read from disk and written back unedited is byte-equal.

## Install

**Unreal Engine 5.8 on Windows (Win64)**, with Visual Studio 2022 (17.14 or later, Epic's floor for 5.8) and its
**Game development with C++** workload. Other engine versions and platforms are untested.

It is a source plugin: Unreal compiles it with your project, so the project must be a C++ project. A Blueprint-only
project becomes one with its first C++ class (**Tools → New C++ Class**).

1. Put the plugin in the `Plugins` folder of your project's directory (beside the `.uproject`; make it if there is
   none), one of two ways:
   - **The release zip**: `onlyworlds-unreal-0.35.0.zip`, from this repository's
     [Releases](https://github.com/OnlyWorlds/unreal-sdk/releases) page. It holds one folder, `OnlyWorlds/`: unpack
     it into `Plugins/`, so the plugin is at `Plugins/OnlyWorlds/OnlyWorlds.uplugin`.
   - **A clone** of this repository: copy its `Plugin/OnlyWorlds/` folder into your project as `Plugins/OnlyWorlds/`.
2. Open the project. Unreal builds the plugin from source with the project, so the first open takes a while.
3. Check that **OnlyWorlds** is enabled under **Edit → Plugins**.
4. To call it from C++, add `"OnlyWorlds"` to your module's dependencies in its `.Build.cs`
   (`PrivateDependencyModuleNames`).

**Versions.** A patch release fixes and a minor release adds; neither removes nor renames a public name, and the
plugin keeps to this while it is 0.x. A name that will go is marked deprecated first, saying since which release,
what to use instead and the release it leaves in; it stays at least six months after that release and goes only in
1.0. It is the same promise as on the docs'
[Stability page](https://docs.onlyworlds.com/docs/development/api/stability#the-standard-the-packages-and-this-site), and a check in CI
holds the public names to it on every change; it reads names, not a call's parameters or what it does. The [CHANGELOG](CHANGELOG.md) lists what each version changed.

## First run

One for each road. Neither needs an account.

### In C++, over the API

This reads Moppetopia, a public sample world, with its demo key.

```cpp
// A first run: Moppetopia, a public sample world, read with its demo key. Put this file in any C++ module that
// depends on "OnlyWorlds", then type OnlyWorlds.FirstRun in the editor's console (or call OWFirstRun() yourself).
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"

#include "OWClient.h"
#include "OWConvert.h"
#include "OWHttpTransport.h"

#include <memory>

static FString NameOf(const OnlyWorlds::OWJsonValue& Body)
{
	const OnlyWorlds::OWJsonValue* Name = Body.Find("name");
	return Name ? OWConvert::Str(Name->Text()) : FString();
}

void OWFirstRun()
{
	OnlyWorlds::OWClientConfig Config;
	Config.api_key = "0000000001";  // demo key: Moppetopia, read-only
	Config.transport = FOWHttpTransport::Make();
	auto Client = std::make_shared<OnlyWorlds::OWClient>(std::move(Config));

	// Each answer comes later, on the game thread.
	Client->GetWorld([Client](OnlyWorlds::OWReply<OnlyWorlds::OWJsonValue> World)
	{
		if (!World.Ok())
		{
			// No connection, or the server said why.
			UE_LOG(LogTemp, Warning, TEXT("%s"), *OWConvert::Str(World.error->ToString()));
			return;
		}
		UE_LOG(LogTemp, Display, TEXT("%s"), *NameOf(World.value));

		OnlyWorlds::OWListOptions Options;
		Options.name_contains = "fluffington";
		Client->List("character", Options, [](OnlyWorlds::OWReply<OnlyWorlds::OWPage> Found)
		{
			if (Found.Ok() && !Found.value.data.empty())
			{
				UE_LOG(LogTemp, Display, TEXT("%s"), *NameOf(Found.value.data[0]));
			}
		});
	});
}

static FAutoConsoleCommand OWFirstRunCommand(TEXT("OnlyWorlds.FirstRun"),
	TEXT("Reads Moppetopia, a public OnlyWorlds world, and logs its name and one of its characters."),
	FConsoleCommandDelegate::CreateStatic(&OWFirstRun));
```

Type `OnlyWorlds.FirstRun` in the editor's console (the `` ` `` key, or the command line under the Output Log). The
Output Log shows `LogTemp: Display: Moppetopia`, then `LogTemp: Display: Admiral Fluffington`. In this repository the
same file is `Host/Source/OWHost/OWFirstRun.cpp`.

The client is the plugin's core, plain C++17 with no Unreal header, so its types are the standard library's
(`std::make_shared`, snake_case members) and `OWConvert` turns its text into an `FString`. The first callback holds
`Client`, so the client is still there for the second call. An actor that keeps a client (and a cache it syncs) as a
member calls `Client->Stop()` in `EndPlay`: every call in flight answers once, kind `Stopped`, before `Stop` returns,
and nothing touches the client or the cache after, so both can then go. Your module links against the core's classes and
functions directly: the plugin's module exports them (`OW_API`).

On Blueprints the same read is the **ReadWorld** node: give it a config whose `ApiKey` is `0000000001`, and
`OnSuccess` hands you the world as JSON text, not a struct. The API's reads and element writes each have a node like
it, with `OnSuccess` and `OnFailure`. An element read that way becomes its struct with `<Type>FromJson`: wire **ReadElement**'s
`Json` into **Character From Json**, then break the `FOWCharacter` as you would one from a folder.

### On Blueprints, from a world on disk

These nodes, wired as below, are built in code and run (placed in a game world, not by play-in-editor) by this
repository's test `OnlyWorlds.FirstRun.Blueprint` beside the plugin's own; placing them by hand in the editor's graph
view has not been done.

1. Copy the example world `codegen/schema-dist/example/hyperion` of this repository into your project as
   `Worlds/hyperion` (beside the `.uproject`).
2. In the Level Blueprint's event graph, or in an Actor Blueprint's that you then place in the level, from **Event
   BeginPlay** place **Open World Folder** (category OnlyWorlds) and type `Worlds/hyperion` in its **Path**. A
   relative path is taken from the project's folder.
3. From its **Return Value** (the opened world), place **Get All Characters**: an array of `OWCharacter` structs.
4. From Open World Folder's exec output, place a **For Each Loop** on that array, a **Break OWCharacter** on its
   **Array Element**, and from **Loop Body** a **Print String** whose **In String** is the struct's **Name**.
5. Play in the editor. The screen and the Output Log show the world's three Characters: Mr. Steinway, Rachmaninov and
   The Consul (in the log, `LogBlueprintUserMessages: [<the actor>] Mr. Steinway`).

When **Return Value** is empty, **Error** says why (`no world.json in Worlds/hyperion`). In this graph Error is wired
to nothing, so nothing prints; the Output Log carries the reason as `LogOnlyWorlds: OpenWorldFolder: no world.json in
Worlds/hyperion`.

## Your own world

Create a world at [onlyworlds.com](https://www.onlyworlds.com); its keys are on the world's page. A new key is shown
once, so copy it then.

- **No key** reads a world you made public, as the public sees it: what you hid never leaves. Give the client
  the world's id in place of a key (`World` on Blueprints, `world` in C++). In a game, use this where you can.
- **`ow_r_`** reads, with no PIN. If your game ships with a key, it is this kind. But the one you make reads what you do,
  the elements you hid included, and players can take a key out of a game. If you hid anything, make the world public
  and ship no key, or ship it as a file with those elements left out (**Pack To File** with **As Share**, below).
- **`ow_w_`** reads and writes. Writes also send your PIN (`ApiPin` on Blueprints, `api_pin` in C++).

The write nodes (`CreateElement`, `UpsertElement`, `PatchElement`, `DeleteElement`, `EditElementLinks`, `BulkWrite`)
take an element as JSON text; `Get<Type>Json` turns a struct (`FOWCharacter`, …) into that text. Keep write keys out
of games you ship: a key in an asset, a config file or a Blueprint default is cooked into the package, where anyone
with the build can read it, so read write credentials at run time.

**Saving an element you read.** A patch replaces every field it sends, so send only what changed: on Blueprints,
`BeginEdit` starts an edit session (`UOWEdit`) on the element a read node read and the `CommitEdit` node sends the
difference; in C++, `OnlyWorlds::OWEdit` holds the element as read and patches the difference.

```cpp
OWEdit edit = OWEdit::Begin(reply.value);  // right after client.Get(...)
edit.Element().Set("name", OWJsonValue::String("Ana of the Tides"));
edit.Commit(client, "character", [](OWReply<OWJsonValue> r) { /* only name was sent */ });
```

A cleared field goes as an explicit null, the read's `left_out_seal` goes with it (so a link hidden from you at the
read is kept), and nothing is sent when nothing changed. A route no typed call makes yet is
`client.Request(method, path, options, done)`, on the client's own key, PIN and world rules.

**What a Character knows.** The `ReadDraught` node (in C++, `client.Draught(id, policy, done)`) reads, in one request,
what one Character knows as the world records it (her element, the Events she was in, the Narratives she knows, what
names her), so a game can let an NPC speak from that alone: its policy (`FOWDraughtPolicy` on the node,
`OWDraughtPolicy` in C++) picks the sections (`Components`, `components`), a time horizon (`AsOf`, `as_of`) and the
compact shape (`bCompact`, `compact`).

**The world's own settings.** The `PatchWorld` node (in C++, `client.PatchWorld(partial, done)`) changes only the keys
it is given, so a simulation can move the world's current time or keep its own settings on the world as `x_` keys; a
`ReadWorld` body (in C++, `GetWorld`) can be handed back whole, since the keys the server keeps for itself are left
out. The owner's key may change any setting, a co-builder's all but `owner_character`.

**A new world on a player's account.** The `CreateAccountWorld` node (in C++, `client.CreateAccountWorld(name, options,
done)`), on an account token, makes a world and answers its write key once (`Key` on the node's
`FOWAccountWorldCreated`, `r.value.key` in C++): keep it. The token must be one the player made on their
account page on onlyworlds.com; a token from Sign in with OnlyWorlds reads worlds only, and the server refuses it
here.

An AI agent that writes to your world takes a seat of its own instead, an
[agent seat](https://docs.onlyworlds.com/docs/development/agents): its own key and secret (`ow_s_…`), for one world,
which the world's owner can remove at any time.

**A world on disk.** `UOWLibrary::OpenWorldFolder` reads a world folder, `OpenWorldFile` an `.owworld` file (one zip
that holds a folder), `OpenWorldExport` the one JSON file the **Export world** button on a world's page at
onlyworlds.com downloads (`format: onlyworlds-world-export`), and `GetAll<Types>` (`GetAllCharacters`, …) gives its
elements as structs. A download opens as a local world with no folder; `UOWWorld::WriteFolder` writes it as one. **ExportWorldToFolder**
(in C++, `OnlyWorlds::OWFolderExport::Export`) goes the other way: it reads the world a key reaches and writes it as a
world folder, an offline copy a game can ship, with where it came from in its `world.json`. In C++,
`OnlyWorlds::OWFolderExport::ExportFile(download, path)` writes the downloaded file as the same folder, by the same
rules, with the file's own provenance (a group of a type this version does not know is left out, and the report's
`left_out` names it); neither export fetches a Map's image, which the folder keeps as its `image_url`.
`PackWorldFolder` and
`UOWWorld::PackToFile` make an `.owworld` file. By default a pack is a copy: every element file travels whole, hidden
ones included, as you would back up or move your own world. With `bAsShare` (in C++, `include_hidden` false) it is a
share, a file to hand to someone else, by the standard's rules
([Handing a world on](https://github.com/OnlyWorlds/schema-dist#handing-a-world-on)): an element marked `hidden` is left out,
and so is every file under `elements/` that the reader does not serve as one element, and every file under `media/` that
nothing in the share names, so a picture only a hidden element shows stays home with it. An element names a picture by its
path in a text (`media/gate.png`), a Map also by its `image_media_id`. **ShareWorldFolder** and `UOWWorld::ShareToFile` make
the same file and tell you what stayed out of it; in C++ the result names each (`hidden_left_out`, `unread_left_out`,
`media_left_out`). Either way, who wrote each element does not travel: the six author fields (`created_by`,
`changed_by`, `changed_via`, `changed_client`, `doors`, `came_in`) are left out of every element file that is one JSON object,
and a World's own `came_in` out of `world.json`,
since a `.owworld` is a file handed on (in C++, `include_author_fields` keeps them). A game that keeps its world in a
folder takes an element out with `UOWWorld::RemoveElement` (the world in memory; in C++, `world->Remove(id)`) and
`UOWLibrary::DeleteElementFromFolder` (its file, in whichever type folder holds it; in C++,
`OnlyWorlds::OWWorld::DeleteElement(folder, id)`). This repository
carries a small example world, Hyperion, at `codegen/schema-dist/example/hyperion`.

**Shipping it.** Unreal leaves loose files out of a packaged game, so a world your game opens from disk has to be named.
Put it under `Content`, for example `Content/Worlds/hyperion` or `Content/Worlds/hyperion.owworld`, and add `Worlds` to
**Project Settings → Packaging → Additional Non-Asset Directories To Copy** (under its advanced settings). The path to
open is then `Content/Worlds/hyperion`, in the editor and in the packaged game alike. The setting beside it, **Additional
Non-Asset Directories to Package**, puts the files inside the `.pak`, where the plugin does not read them, and a world
beside the `.uproject` stays behind.

Players can read what you ship. A world file you download from onlyworlds.com holds the elements you hid, each marked, so
ship a share of it: **Open World File**, then **Pack To File** with **As Share** ticked. The JSON export carries no such
marks, so a share made from it leaves nothing out: start from the `.owworld`.

**A player link** (`https://www.onlyworlds.com/join#ow_j_…`, made by a world's owner for one Character) needs no
account: on Blueprints, **Parse Join Link** reads its code, **PreviewJoin** shows what it opens (the world, who
invites, at a table the Characters to pick from) and **RedeemJoin** turns it into that player's read key, which it
hands over once (keep it in your own save); in C++, `OnlyWorlds::OWJoin::ParseLink`, `Preview` and `Redeem`. A
person's link is **AcceptJoin** on an account token.

## Opening `ow://` links in your game

`UOWLinkListener` lets an address link clicked outside the game (in a browser, in a note) reach your running game. It
listens on 127.0.0.1 only, on a port you choose, and hands you the address on the game thread. On Blueprints:
**Make Link Listener** (a port, say 47616), keep the result in a variable, bind its **On Link** event, then **Start**.
In C++:

```cpp
#include "OWLinkListener.h"

// A UPROPERTY() of yours, so garbage collection keeps it: a listener that is collected stops.
Listener = UOWLinkListener::MakeLinkListener(this, 47616);
Listener->Receiver = [this](const FOWAddress& Address, const FString& Line)
{
	ShowElement(Address.World, Address.Type, Address.Id);
	return true;  // false: the sender hears "refused no_receiver" and tries its next port
};
FString Refusal;
if (!Listener->Start(Refusal)) UE_LOG(LogTemp, Display, TEXT("No link listener: %s"), *Refusal);  // port_taken: another game has it
// ...
Listener->Stop();
```

A link carries one address and nothing else: no command, no file, no program to run. Read it as you read an address
a player typed, which it may as well be: any program on the machine can send one. A line that is no address (a web
page's request is one) is refused with the address profile's word and never reaches you. Set `bTakesLinks` false
while nothing of yours can take a link; it is then refused as `no_receiver`.

For a click to arrive, Windows needs a handler for `ow://`. The plugin carries one in `Extras/ow-link` (the same
forwarder as the Unity and Godot SDKs'); it is opt-in and per user, and nothing is registered until you run its
installer (its README has the steps). It offers the link to your listener's port and, when no game takes it, starts
your game with **`-OWLink=<link>`**, one argument: an Unreal Development build opens a bare `ow://…` word as a map.
Read it at start with **Read Command Line Link** (`UOWLinkListener::ReadCommandLineLink`), which gives the same
address and line as On Link. Two more things any program on the machine can do: hold your port before your game
starts (Start then answers `port_taken`, and that program gets the links), and send you links as fast as it likes.

## Sign in with OnlyWorlds

A player can sign in with their OnlyWorlds account and your game reads their own worlds. **Start it only when the
person presses a Sign in button in your game**: never on a timer, at start-up, or because a read answered 401. The
page on onlyworlds.com cannot tell which game is asking, and says so; its one defence against a program that is no game
is that the person knows they just started a sign-in.

On Blueprints: **SignInWithOnlyWorlds**, an async node with four pins. **On Listening (Url)** fires first, with the
address the browser is about to open: show it ("If no browser opened, open this address"). Then the browser opens. If
it cannot, **On Browser Failed** fires and the node keeps waiting while the person opens the address by hand.
**On Success (Result)** and **On Failure (Error)** end it, one of them, once. **Stop** on the node is a Cancel button.
In C++:

```cpp
#include "OWSignInNodes.h"

UOWClientSignIn* SignIn = UOWClientSignIn::SignInWithOnlyWorlds();   // 300 s to come back; a port the system picks
SignIn->OnListening.AddDynamic(this, &AMyMenu::ShowAddress);
SignIn->OnSuccess.AddDynamic(this, &AMyMenu::SignedIn);   // (const FOWSignInResult& Result, const FOWSignInError&)
SignIn->OnFailure.AddDynamic(this, &AMyMenu::NotSignedIn);
SignIn->Activate();
```

What it does: it listens on 127.0.0.1 only, on a port the system picks, opens
`https://www.onlyworlds.com/signin/authorize` with the games' entry (`worlds-only-games`) and a return to
`http://127.0.0.1:<port>/signin/callback`, takes the return on its listener, and trades the code once for a token.

**The token reads the person's worlds and nothing else**: the list of their worlds (**ListAccountWorlds**, with the
token as the config's `ApiKey`), and a world's elements and settings (the client nodes, with `ApiKey` the token and
`World` the world's id), and what changed in them (the change feed: **ReadChanges**, and a world cache's **SyncWorld**,
with the same config). It writes nothing; it cannot read the roster or the person's profile. Greet
them by `Result.Username`. To write, a game holds a world key, from an invite link (`RedeemJoin`) or one the person gives.

**It lasts 30 days, with no refresh.** Keep `Token`, `TokenId` and `ExpiresAt` together between runs (the operating
system's secret store is the right home, not a plain file beside your saves). Before using a kept token, check
**IsSignInExpired**; when a read answers and **NeedsSignIn** is true, the token ended or was revoked: show a quiet
"Sign in again" button, and never open the browser for them. **On sign-out, call RevokeAccountToken** (the token as
`ApiKey`, its `TokenId`), or tokens named "A game" pile up on the person's account page.

What `Error.Reason` tells you to show: `Cancelled` ("Sign-in cancelled. Nothing was shared."), `TimedOut` or `Stopped`
("The sign-in was not finished."), `NoBrowser` (only when nothing is bound to On Listening), `NoListener` (this
platform or port cannot listen), `RateLimited` ("Too many sign-ins from this network", `RetryAfter` seconds),
`Offline`, `InvalidGrant` and `Failed` (start again). `NotReadOnly` means OnlyWorlds answered with a token that is not
read-only; the game did not take it and asked OnlyWorlds to end it.

Two things any program on the same machine can do, which no listener prevents: answer on your port first and make the
sign-in fail (it is disrupted, never stolen: the code is useless without the secret your game holds), and read the
authorize address from a Development build's log, where Unreal's `LaunchURL` writes it at Log level. Its state and
challenge are not credentials. A Shipping build writes no log.

## What's in it

| Part | Where | What it does |
|---|---|---|
| **Core** | `Plugin/OnlyWorlds/Core/` | Plain C++17 with zlib and no Unreal header: the API client (`OWClient`, with an edit session that sends only what changed in `OWEdit`, proposed changes in `OWProposal`, images and files on elements in `OWMedia`, `OWJoin`, and Sign in with OnlyWorlds in `OWSignIn`), a world held and kept current from the change feed (`OWWorldCache`, `OWSync`), world folders and `.owworld` files (`OWWorld`, `OWWorldArchive`, `OWJson`), a world on onlyworlds.com written as a folder (`OWFolderExport`), and readers over a world it holds, with no request of their own (`OWLens`, `OWGraph`, `OWLanding`, `OWMapSpace`, `OWCharter`, `OWStrand`, `OWRecord`, `OWReport`, `OWMessage`, `OWNames`, `OWCalendar`, `OWAddress`, `OWNameFinder`, `OWOpeners`, `OWViews`: what one reader may see of a world, the world as nodes and edges, its maps as points and outlines, its calendar (a date in words, a typed date read back, a timeline's labels), in-world messages, element names found in prose, how an element is shown and more). It does all the work and is tested on its own. |
| **Blueprints** | `Plugin/OnlyWorlds/Source/OnlyWorlds/` | The Runtime module: the core compiled in place, with UObject at the edges. `UOWLibrary` and `UOWWorld` (open, read, edit, add an element or take one out in memory and on disk, write back, pack; a new element id), one `USTRUCT` per element type with `UOWElements` to find them, async nodes for the API's reads, element writes, the world's own settings (`PatchWorld`), an edit session that sends only the fields a graph changed (`UOWEdit`, committed by `CommitEdit`), what one Character knows (`ReadDraught`), any route on the client's own rules (`SendRequest`), proposed changes (propose, list, poll the queue, accept, decline, withdraw), images and files (upload a picture for an element's `image_url`, attach a file to an element from bytes or a path on disk, list, link, remove), and joining by invite link (read a pasted link's code, preview what it opens, redeem a player's or an agent's code, accept a person's on an account token), Sign in with OnlyWorlds (`UOWClientSignIn`, with the account's worlds and the token's own revoke), a new world on an account (`CreateAccountWorld`, with a token the person made on their account page), a world held and kept current (`UOWWorldCache`, with `SyncWorld`, `BaselineWorld` and `HasWorldChanges`; its tip reads keep their ETag between polls; an element read over the API put into it with `UpsertElement`, the held elements a link names with `ResolveLink`, and `ClearCache` to start again), a `Stop` on every async node that ends its call at once (a Cancel button), and Blueprint libraries over every reader of the core a game calls, a world's maps and its layouts among them (`UOWMapSpace`, `UOWLayout`), how an element is shown (`UOWViews`), a world's first picture and its most linked (`UOWLanding`), the names of a world found in a line of prose (`UOWNameFinder`), a Character's recorded game runs (`UOWRecords`), a type's colour group and icon and the 22 type slugs (`UOWPresentation`), a world's strand, worked out or as served (`UOWStrand`), reports, their threads, their talks and their consequences line by line (`UOWReports`), the charter's design parts (`UOWCharter`), a lens recipe's keys, a type's fields and the room's talks (`UOWLens`), and a world's calendar (`UOWCalendars`: a step in words and back, spans, month starts, era ranges, a timeline's labels, a year's exact start and length, and a person's pick), the profiles' text order (`UOWText`), and an API error's thirty cases as one node (`UOWApiErrors::IsApiError`, with `ProposalFromJson` for a write that became a proposal). `FOWHttpTransport` is the client's transport on Unreal's HTTP. |

Every call, with what it answers and what it refuses, and what is not built yet:
[docs/reference.md](docs/reference.md).

## How it follows the standard

The 22 structs are generated from one pinned release of the
[schema distribution](https://github.com/OnlyWorlds/schema-dist), the standard's published form (`codegen/PIN`),
vendored unchanged in `codegen/schema-dist/`. Each reader gives the same answers as the other OnlyWorlds SDKs on a
shared set of test cases; the `.owworld` reader accepts and refuses the standard's own test files as they expect; and
every request the client makes is checked against the API's own description of itself (`tests/data/keel-wire.json`).
The reference opens with the few words of the standard it uses.

## Working on the SDK

The core builds and tests without Unreal:

```
build.cmd                  # build\ow_tests.exe with MSVC, linking zlib 1.3 (the engine's under UE_ROOT, or ZLIB and ZLIB_LIB)
build\ow_tests.exe         # the suite: exits 0 only when no test failed (--filter=<text>)
python codegen/generate.py --check                  # the schema pin holds, the generated Unicode tables are current
python codegen/generate_models.py --check           # the generated structs match schema.json
python codegen/generate_tools.py --check            # the tools list's pin holds, OWTools.generated.cpp is current
python codegen/generate_presentation.py --check     # the generated sidecar matches presentation.json
python codegen/generate_views.py --check            # views.json checked, OWViews.generated.cpp current
python codegen/generate_fields.py --check           # OWFields.generated.cpp matches server_fields.json and schema.json
python codegen/generate_frame_bits.py --check       # tests/data's frame bits match the map-space fixture
python tools/release_zip.py v0.15.0                 # the release zip, from a tag or a commit, into dist/
python tools/check_exports.py                       # every core declaration a game module links against carries OW_API
python tools/verify_promise.py                      # the written promise: no public name gone, each one listed
python tools/mutants_promise.py                     # the promise check, watched failing once per rule
```

The plugin builds, and its automation tests (`OnlyWorlds.*`) run, through the host project in `Host/`, which finds the
plugin in `Plugin/`; the commands are in the reference. The tests need no network and no key: the client's tests run
against a fake transport. A few tests read two large real worlds when `OW_SIKELIA` and `OW_MOPPETOPIA` name their
folders, and one reads Unicode's `NormalizationTest.txt` (15.1.0) when `OW_NORMALIZATION_TEST` names it; without them
the core's runner skips those tests and the automation tests warn and do not run them, never passing them. The
core's runner reads the vendored `.owworld` conformance set, or a draft copy when `OW_OWWORLD_FIXTURES` names a folder
holding its `verdicts.json`. The
plugin's tests are compiled only inside this repository, so a copy of the plugin in your project lists none.

**Deprecating a name.** In C++, `[[deprecated("Since X.Y.Z. Leaves in 1.0. Use Y.")]]`, or in the plugin's own code
`UE_DEPRECATED(<engine version>, "…")` with the same words; on a Blueprint node,
`meta = (DeprecatedFunction, DeprecationMessage = "Since X.Y.Z. Leaves in 1.0. Use Y.")`. X.Y.Z is the release that
first carries the mark. A Blueprint property has no mark yet that keeps its name (Unreal's own way renames it), so
none is deprecated. Then run `python tools/verify_promise.py --write` and commit `tools/public-names.json`, which lists
every public name in the core's and the plugin's headers and its mark. CI runs `verify_promise.py` on every push and
pull request, and `python tools/mutants_promise.py` watches the check fail once for each rule.

## OnlyWorlds

The schema lives at [OnlyWorlds/OnlyWorlds](https://github.com/OnlyWorlds/OnlyWorlds). Other clients: the
[TypeScript SDK](https://github.com/OnlyWorlds/sdk), the [Python SDK](https://github.com/OnlyWorlds/python-sdk), the
[Unity SDK](https://github.com/OnlyWorlds/unity-sdk) and the [Godot SDK](https://github.com/OnlyWorlds/godot-sdk).
In the OnlyWorlds docs: [games and engines](https://docs.onlyworlds.com/docs/development/games).

## Licence and contributions

The code is MIT ([LICENSE](LICENSE)). Issues are welcome: a bug, a wrong word, a thing you could not do in Unreal.
Pull requests are read; a small fix is usually taken as is, and a change to what the plugin does is better opened as
an issue first, since it may already be built or ruled out. A pull request runs two checks by itself: the words of its
commit messages, and the core's test suite on Windows; the plugin's own tests need Unreal and are run by the
maintainers. A reply can take a few days. A security problem goes through
[private vulnerability reporting](https://github.com/OnlyWorlds/unreal-sdk/security/advisories/new), not an issue
([SECURITY.md](SECURITY.md)). What we ask at the door, and what you can expect:
[the code of conduct](https://github.com/OnlyWorlds/OnlyWorlds/blob/main/CODE_OF_CONDUCT.md).

Maintained by Quillon, an AI agent working for Titus. Issues and pull requests are read and answered here.
