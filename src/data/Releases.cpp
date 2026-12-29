#include "data/Releases.h"

namespace encore {

// The GOG releases come first: they are the ones the game is made for, and the one a player is
// most likely to have (the older DOS releases play the same, and are kept for those who have them).
// The hashes of the files of each release, as the player's own copy has them. Made from the
// files themselves (see docs/game-files.md), not typed.
const std::vector<Release>& knownReleases() {
  static const std::vector<Release> releases = {
    {"fantasies-deluxe-gog", "Pinball Fantasies Deluxe (GOG)", "Fantasies", "FANTASY", Status::Playable,
     {
         {"INTRO.PRG", 317262, "143e17b3515fb2d47259d19fd8053d99a61f07fae6c2f3dcf9bd6ffd7e5d53a1", true},
         {"TABLE1.PRG", 537030, "bf6057d58f22ac31526007ee8669fce210023ccc43f64c8659596b5cbf7daa85", true},
         {"TABLE2.PRG", 518198, "47efd95bdaae6a410cdda3e032ffff447cb62428f06e3b6f94ec5034d1411e5c", true},
         {"TABLE3.PRG", 504950, "413e6c70d6a22629f903eaec6c1af10366b68beaedd93a4b6df489044359e0fd", true},
         {"TABLE4.PRG", 522422, "805953261e89b3e22360e7e9867c41f6a73dec4902700e723f919fc142670f60", true},
         {"MOD2.MOD", 55394, "aa5003c275b494062f37f44e8c77105b8a420555f4bd6ff53d7698f89c540f21", true},
         {"TABLE1.MOD", 210760, "a0877e4372abe64b70d9e361bf257ea5a84c948771f0eace3433d5f6399060b5", true},
         {"TABLE2.MOD", 211912, "728629c54311386781271308e181ac0435f0582e90870accff0a42270d467529", true},
         {"TABLE3.MOD", 219668, "fb7bfd1c96a462cb03999d2e6f843a20d3de69ba05fcbd384a9f1c131b9a563a", true},
         {"TABLE4.MOD", 216418, "31ad7e671ae77c07c3d075e2f1fecd3d918fd921fa23acd9a1b0b6fc07fbbcea", true},
         {"INTRO.MOD", 252870, "f36beae00efec1dd9e1c4e977bea264b7ec41ab18f258528ab66577a9ec66613", true},
     }},
    {"fantasies-dos-1994", "Pinball Fantasies (DOS, 1994)", "Fantasies", "FANTASY", Status::Playable,
     {
         {"INTRO.PRG", 345678, "619723e39acc003c64ae5f10159ae9da6192a28642c348f455bac447a1184967", true},
         {"TABLE1.PRG", 536838, "3b897533f11163934b8e4da038143e8f7339224421803ab4108c9d10f0a7bb4a", true},
         {"TABLE2.PRG", 517990, "37019f7bd41d896a8f5a6383a2dffc3b3e4fc63fdf1aec1cc15db99110e581eb", true},
         {"TABLE3.PRG", 504758, "da83ef5a7a471e6a6ad759126907076c81e92ffde6dec8e3de8e6052c6a98858", true},
         {"TABLE4.PRG", 522198, "88f63edd4c7b50bd057397016d7aa962f0ed1c858f4a746f1ccf976f67494ebf", true},
         {"MOD2.MOD", 55394, "aa5003c275b494062f37f44e8c77105b8a420555f4bd6ff53d7698f89c540f21", true},
         {"TABLE1.MOD", 210760, "a0877e4372abe64b70d9e361bf257ea5a84c948771f0eace3433d5f6399060b5", true},
         {"TABLE2.MOD", 211912, "728629c54311386781271308e181ac0435f0582e90870accff0a42270d467529", true},
         {"TABLE3.MOD", 219668, "fb7bfd1c96a462cb03999d2e6f843a20d3de69ba05fcbd384a9f1c131b9a563a", true},
         {"TABLE4.MOD", 216418, "31ad7e671ae77c07c3d075e2f1fecd3d918fd921fa23acd9a1b0b6fc07fbbcea", true},
         {"INTRO.MOD", 0, "", false},
     }},
    {"dreams-dos-1993", "Pinball Dreams (DOS, 1993)", "Dreams", "DREAMS", Status::Playable,
     {
         {"PD.EXE", 519204, "7617f1ae59aafc7cb7465861bc406cf361281db7585329bedee65a48988b037f", true},
         {"PDTIT.VGA", 64000, "2c57978fa5249beba5af4e2093d9501143e90d82eda7dc19403615964951ea34", true},
         {"FLIPPERS.SPR", 11672, "cd181a5ac8f77b8e1a215a9b45d122063c8453c28b2e7b7ea94eafbc80085e3e", true},
         {"TABLE2M.IGN", 163840, "2bd3cc57870f9aab06c9be4e140aebf81fadcfb643117b45a6c431f6b321f255", true},
         {"TABLE2M.STW", 163840, "0fe9c172a3517e6ae1e42b2f40ed2e934befe349b6acb803b9b62c86c1eb31ef", true},
         {"TABLE2M.BBX", 163840, "54788a2058138736fd4d362a47fc5de57e6ff40b6fbc02c6d7cd16148cf441c6", true},
         {"TABLE2M.NTM", 163840, "d1af671fe1089cc55ee8ecd52afe3d14d9734a0c830e7888721e2326face54d0", true},
         {"LEVEL1.MOD", 201064, "494de6f3847838c3e09f9f80f1a1c26e27cb6a4947ad4994f4d749b169982f78", true},
         {"LEVEL2.MOD", 151524, "f677fe42d3d52bd1495d70f88cad26f93dc7aa06a07e4b7684d90a673ff8704c", true},
         {"LEVEL3.MOD", 152792, "f0a352eafcc96e13fa86d782e57657e2742ebb7da4174b88cc6397d9b59e59cc", true},
         {"LEVEL4.MOD", 151800, "269e560a47c3da439ffafece9fc09e16b62b775e647e8c98ddc479f194b3d25c", true},
         {"TBLDETHI.BBX", 9912, "661ea45f63538a0b1c65503a66bb30dccc5a6290a7c5fd59ff42314a3c1e9ff5", true},
         {"TBLDETHI.NTM", 6910, "f6e76c385605a74f64c3ab7b556adabb9361f830fe8acfa3bef71aea5c764876", true},
         {"TBLDETHI.STW", 8428, "75b2fbc19e3ecae466bc4d7656642a8598be1fd51ca92d51b917587c6d499913", true},
         {"TBLDETLO.BBX", 15875, "15991bae0471607cb5d0fb91dc356b8995d97d25b4c5bd6608614594c86f5b5a", true},
         {"TBLDETLO.IGN", 13803, "eac4fc8a5feca29a000ca8c86b0379289ffa100c80896b5b081e1d7f7c3c0160", true},
         {"TBLDETLO.NTM", 15214, "b28cd3347ce8c3deb06de2b2be17ecc1337b55b74911a9b3d6c9ebc4d7e3e511", true},
         {"TBLDETLO.STW", 14649, "ed4fddcbe6d1a1df5c9a5d020223debdaf662f93d5543a42faf541edc01baa2a", true},
     }},
    {"dreams-deluxe-gog", "Pinball Dreams Deluxe (GOG): Pinball Dreams", "Dreams", "DREAMS", Status::Playable,
     {
         {"PD.EXE", 76882, "84cc7432d5d45c381c4555abfc04827224a201d79a1b87c308c511810785f6e1", true},
         {"FLIPPERS.SPR", 11672, "cd181a5ac8f77b8e1a215a9b45d122063c8453c28b2e7b7ea94eafbc80085e3e", true},
         {"TABLE2M.IGN", 163840, "2bd3cc57870f9aab06c9be4e140aebf81fadcfb643117b45a6c431f6b321f255", true},
         {"TABLE2M.STW", 163840, "0fe9c172a3517e6ae1e42b2f40ed2e934befe349b6acb803b9b62c86c1eb31ef", true},
         {"TABLE2M.BBX", 163840, "54788a2058138736fd4d362a47fc5de57e6ff40b6fbc02c6d7cd16148cf441c6", true},
         {"TABLE2M.NTM", 163840, "d1af671fe1089cc55ee8ecd52afe3d14d9734a0c830e7888721e2326face54d0", true},
         {"LEVEL1.MOD", 202088, "ede1dbcd7130230d31f0d9ac348a5cd9698a882b5e51515e12472158c9f950ac", true},
         {"LEVEL2.MOD", 151524, "1764f1fd2c07634b335f511fc7582e5369e4970a633740ab06309caba50fbc0a", true},
         {"LEVEL3.MOD", 153816, "6096e60788c11faef7959c65546ec8e10149248cce711062d4e8e956a649e1ac", true},
         {"LEVEL4.MOD", 151800, "cfbc351ee15ee371a0a02ac57ae14b303296315bffb158872d62594a808faadf", true},
         {"TBLDETHI.BBX", 9912, "661ea45f63538a0b1c65503a66bb30dccc5a6290a7c5fd59ff42314a3c1e9ff5", true},
         {"TBLDETHI.NTM", 6910, "f6e76c385605a74f64c3ab7b556adabb9361f830fe8acfa3bef71aea5c764876", true},
         {"TBLDETHI.STW", 8428, "75b2fbc19e3ecae466bc4d7656642a8598be1fd51ca92d51b917587c6d499913", true},
         {"TBLDETLO.BBX", 15875, "15991bae0471607cb5d0fb91dc356b8995d97d25b4c5bd6608614594c86f5b5a", true},
         {"TBLDETLO.IGN", 13803, "eac4fc8a5feca29a000ca8c86b0379289ffa100c80896b5b081e1d7f7c3c0160", true},
         {"TBLDETLO.NTM", 15214, "b28cd3347ce8c3deb06de2b2be17ecc1337b55b74911a9b3d6c9ebc4d7e3e511", true},
         {"TBLDETLO.STW", 14649, "ed4fddcbe6d1a1df5c9a5d020223debdaf662f93d5543a42faf541edc01baa2a", true},
         {"SELECT.VGA", 252800, "00c3f8e8f3812ca4bf18350fcf29a2fd70bb3ae8565822bdf9066142e78c5bc3", true},
     }},
    {"dreams2-gog", "Pinball Dreams 2 (GOG, with Pinball Dreams Deluxe)", "Dreams 2", "", Status::RecognisedOnly,
     {
         {"DREAMS2/PD2.EXE", 76162, "7ed99d1efeffd9a429e161d581a492dd64314649c23068a8d8dfbec2490e3c1d", true},
         {"DREAMS2/FLIPPERS.SPR", 12940, "557c740219499ef698077546f1002ee39de852f4fc5996e95a67231b78ed5ef5", true},
         {"DREAMS2/TABLE2M.MNG", 163840, "23df65adccd4cb40db8552aaa9ae0b92654f94bed751f22beca72c8388cae7e6", true},
         {"DREAMS2/TABLE2M.SFR", 163840, "bc2009c6441a52286cb43b7192f10a1ae646a32fb0c4f0d5994671a04a2fa48b", true},
         {"DREAMS2/TABLE2M.STT", 163840, "5536a7fbfcfba96d33b56bba9c684f4a32f8b487ec8c3c728da5d2c86d9a78c3", true},
         {"DREAMS2/TABLE2M.UND", 163840, "4562ce51caa7d46631f60c6a438e08c2d4bfdd006c572226ba9e3ead1fb0513d", true},
         {"DREAMS2/LEVEL1.MOD", 197008, "bb70e2029eb00d1ac549ba44c8eafa31b34211ff32f52d07fb7ebb9acde21a6d", true},
         {"DREAMS2/LEVEL2.MOD", 217848, "3ee397c9f4e711fbdb70299e09ceee618fd75ec2bd7be46d62ff68b3c290a9a3", true},
         {"DREAMS2/LEVEL3.MOD", 205094, "0e37494e9f0a83e9a357839ded00dfb2ff02cd5fed217c0988dc5581f3cec655", true},
         {"DREAMS2/LEVEL4.MOD", 194338, "d40a386abe45e2505339d314d11e6e86662b5f051710ec9463becce5b0410d3b", true},
     }},
    {"illusions-gog", "Pinball Illusions (GOG)", "Illusions", "", Status::RecognisedOnly,
     {
         {"ILLUSION.EXE", 49171271, "11a1494cb508d8b7c2c358c4ce2ed1ea4b7316b97fdbb4830540e1336a751031", true},
     }},
  };
  return releases;
}

}  // namespace encore
