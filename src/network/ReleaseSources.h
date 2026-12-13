#pragma once

// Where the update check asks for the latest release, in the order it asks.
//
// FORK CHANGE (CrossBoy): this list is CrossBoy's releases, and it is one
// entry. Left pointing at CrossPlay, "check for update" would fetch a stock
// CrossPlay build and flash it over the top, losing the Game Boy app, the
// gamepad stack and every CrossBoy setting -- the same failure CrossPlay
// itself avoided by repointing away from upstream CrossPoint, one level up the
// fork chain, where it would also have been a cross-chip flash.
//
// CrossPlay asks its own site first (`crossplay.ma-r-s.com/api/latest`, which
// answers with GitHub's JSON verbatim) so that the one request nearly every
// device makes can be counted on its board, and falls back to GitHub when the
// site does not answer. CrossBoy drops that first source rather than
// repointing it, for two independent reasons: the site answers with
// CrossPlay's releases, which is the wrong firmware, and it is somebody
// else's host, which a fork must not send its device reports to.
//
// That leaves GitHub alone, which is what the check asked before the site was
// added. CrossBoy sends no device reports anywhere, so nothing counts an
// update check.

namespace release_sources {

constexpr const char* const kUrls[] = {
    "https://api.github.com/repos/hakarune/CrossBoy/releases/latest",
};
constexpr int kCount = static_cast<int>(sizeof(kUrls) / sizeof(kUrls[0]));

}  // namespace release_sources
