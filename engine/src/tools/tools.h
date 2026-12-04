// Engine subcommands that are not the UCI protocol.
//
// `bench` and `perft` live in the UCI layer because a GUI may ask for them.
// These are for the tuning and training workflows and are only ever run from
// a shell:
//
//   horizon datagen --games 20000 --nodes 5000 --out data/quiet.epd
//   horizon datagen --net nets/gen0/final.hnn --positions 200000000
//       --per-game 0 --format packed --out data/gen1   (a shard per thread)
//   horizon texel --data data/quiet.epd --out tuned.h
//   horizon pack --out data/lichess.bin < positions.txt
//   horizon unpack data/lichess.bin 10
//   horizon epd tests/epd/wac.epd --movetime 1000 [--net nets/gen2/final.hnn]
//
// `texel` needs the evaluation's tables to be mutable, so it only exists in
// a build configured with -DHORIZON_TEXEL=ON. In any other build it says so
// and exits, rather than being silently absent.

#ifndef HORIZON_TOOLS_H
#define HORIZON_TOOLS_H

#include <iosfwd>
#include <string>
#include <vector>

namespace horizon::tools {

// `args` is everything after the subcommand name. Returns a process exit
// code.
int datagen(const std::vector<std::string>& args, std::ostream& out);
int texel(const std::vector<std::string>& args, std::ostream& out);
int pack(const std::vector<std::string>& args, std::ostream& out);
int unpack(const std::vector<std::string>& args, std::ostream& out);
int epd(const std::vector<std::string>& args, std::ostream& out);

}  // namespace horizon::tools

#endif  // HORIZON_TOOLS_H
