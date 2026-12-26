#pragma once
// Which of the links a content folder of a world lists (elements/, spatial/, media/ and what is under them) stand where
// a file or folder would be carried. Shared by the folder reader (OWWorld.cpp) and the archive's collector
// (OWWorldArchive.cpp); no header a game includes.

#include <string>
#include <vector>

namespace OnlyWorlds {
namespace OWWorldArchive {

// Of `names`, the links in the folder `dir`, add to `links` as `rel/name` each one not left out for its name.
void LinksCarried(const std::string& dir, const std::string& rel, const std::vector<std::string>& names,
                  std::vector<std::string>& links);

}  // namespace OWWorldArchive
}  // namespace OnlyWorlds
