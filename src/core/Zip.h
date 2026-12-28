#pragma once
// Reading a zip archive held in memory: the entries it lists, unpacked with this project's
// own inflate. Stored and deflated entries only, which is all a normal archive holds.
#include <functional>
#include <string>
#include <vector>

#include "core/Types.h"

namespace encore {

struct ZipEntry {
  std::string name;  ///< as the archive spells it, with forward slashes
  Bytes data;
};

/// Whether `zip` holds an archive: its end record is there (bytes in front of it do not matter).
bool isZip(ByteView zip);

/// Every file in the archive, folders left out. Empty when it cannot be read.
///
/// Bytes in front of the archive are allowed (a self-extracting installer is a shell script or
/// a program with the zip stuck on the end): the offsets in a zip are counted from where it
/// begins, and that is found from where its directory ends.
std::vector<ZipEntry> readZip(ByteView zip);

/// The same, unpacking only the files `wanted` says yes to (given the name as the archive
/// spells it and the size it unpacks to), so that a big installer's music is not unpacked to
/// find its game.
std::vector<ZipEntry> readZip(ByteView zip, const std::function<bool(const std::string&, std::size_t)>& wanted);

}  // namespace encore
