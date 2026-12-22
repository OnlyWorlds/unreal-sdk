# AGENTS.md: the OnlyWorlds SDK for Unreal

For an AI working in an Unreal project that uses this plugin. The plugin is `Plugin/OnlyWorlds/` here and
`Plugins/OnlyWorlds/` in a project that installed it; the other paths here are in this repository only.

## What it is

[OnlyWorlds](https://www.onlyworlds.com) is an open standard for world data: a world's characters, places, events and
lore as elements of 22 types, linked by id, that any tool can read. This plugin brings such a world into an Unreal
game: read at run time over the onlyworlds.com API, or shipped with the game as a folder of JSON files. A C++ source
plugin for Unreal Engine 5.8 on Win64, with a struct for each of the 22 element types. Install: unpack the release zip
into a C++ project's `Plugins/` (the plugin at `Plugins/OnlyWorlds/OnlyWorlds.uplugin`); to call it from C++, add
`"OnlyWorlds"` to your module's `PrivateDependencyModuleNames` in its `.Build.cs`. Two roads: a world on disk gives
Blueprint structs (`OpenWorldFolder`, then `GetAllCharacters`, ...); the API's nodes answer JSON text, which
`<Type>FromJson` (C++: `OWFromJson`) turns into the same structs.

## Try it with no account

The demo key `0000000001` reads Moppetopia, a public sample world, read-only:

```cpp
OnlyWorlds::OWClientConfig Config;
Config.api_key = "0000000001";  // demo key: Moppetopia, read-only
Config.transport = FOWHttpTransport::Make();
```

`README.md`, section First run, has the whole file (`Host/Source/OWHost/OWFirstRun.cpp` here) and a Blueprint graph
that reads the example world `codegen/schema-dist/example/hyperion` from disk with no server.

## Where to read next

1. `README.md`, by section: Install, First run, Your own world, Sign in with OnlyWorlds, What's in it (the C++ core
   and the Blueprint module), How it follows the standard.
2. `docs/reference.md`: every call, with what it answers and what it refuses, and what is not built yet.
3. Games: https://docs.onlyworlds.com/docs/development/games (no Unreal page in the docs yet; its Unreal row links here)
4. The docs' index for AI agents: https://docs.onlyworlds.com/llms.txt (Markdown copies of the pages, by topic)

## What not to invent

- **The 22 element types and their fields are fixed by the OnlyWorlds standard.** Never add a type or a field. The
  structs are generated into `Plugin/OnlyWorlds/Source/OnlyWorlds/Public/OWModels.h` and `OWModelsJson.h` (do not
  edit) from the pinned schema release in `codegen/PIN`, vendored in `codegen/schema-dist/`, whose `schema.json` lists
  every field with its kind and link target. Your own data goes in an extension field (`x_yourgame_*`).
- **A link field names a relation and the type it points at**: a Character's `birthplace` holds one Location's id. A
  list of links is changed with `EditElementLinks`, which adds or removes ids; a PATCH of the list replaces it whole.
- **A PATCH replaces each field it receives**: send only what changed, never a whole element you read earlier.
- **Fixtures pin reading and writing**: `codegen/schema-dist/fixtures/owworld/` (`.owworld` files a reader must accept
  or refuse, with `verdicts.json`), `codegen/schema-dist/fixtures/folder-writer/` (how a world folder's files are
  named), and `tests/data/keel-wire.json` (the API's own description, which every request is checked against). The
  core's suite: `build.cmd`, then `build\ow_tests.exe`, no network and no key.
- **Never put a real key or PIN in a repository, an asset, a config file or a Blueprint default**: it is cooked into
  the package. A game reads a public world with no key (`world`, its id, in the client's config), as the public sees it. If
  it ships with a key, that is a read key (`ow_r_`), and one its owner made also reads the elements they hid. Read write
  credentials at run time. An AI that writes takes an agent seat of its own:
  https://docs.onlyworlds.com/docs/development/agents

## Where changes are

- `CHANGELOG.md`: what each version changed.
- Stability: https://docs.onlyworlds.com/docs/development/api/stability (a patch fixes, a minor adds; no public name is
  removed or renamed before 1.0, and a name that will go is marked deprecated first).
