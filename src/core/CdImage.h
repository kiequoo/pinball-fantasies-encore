#pragma once
// Reading the files of a CD image held in memory: an ISO 9660 disc, as a plain .iso (2048-byte
// sectors) or as a raw rip (2352 bytes a sector, with the sync and header the drive reads before
// each sector's data, as GOG's `game.gog` is). Only the files are read, not the audio tracks, and
// nothing is run.
#include <functional>
#include <string>
#include <vector>

#include "core/Types.h"
#include "core/Zip.h"

namespace encore {

/// Every file on the disc, as the archive reader gives them (`ZipEntry`: the path from the
/// disc's root with forward slashes and no `;1` version, and the contents), folders left out.
/// Empty when `image` is not a disc this reader knows, or holds no file. `wanted`, if there is
/// one, is asked for each path and size first, so that a file it says no to is not copied.
std::vector<ZipEntry> readCdImage(ByteView image, const std::function<bool(const std::string&, std::size_t)>& wanted = nullptr);

/// Whether the bytes begin an ISO 9660 disc this reader can open (any of the layouts above).
bool isCdImage(ByteView image);

}  // namespace encore
