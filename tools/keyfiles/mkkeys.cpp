// Prints BlindCraft's key files as hex for emu_test.py to feed to StarCraft:
//   mkkeys <cd key> <owner>   ->  gid, clh, ccd (one per line)
#include <cstdio>

#include "core/StarKey.h"

static void hex(const bc::starkey::Bytes& b) {
  for (auto c : b) std::printf("%02x", c);
  std::printf("\n");
}

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  hex(bc::starkey::makeGid(argv[1]));
  hex(bc::starkey::makeClh(argv[2]));
  hex(bc::starkey::makeCcd(argv[1]));
  return 0;
}
