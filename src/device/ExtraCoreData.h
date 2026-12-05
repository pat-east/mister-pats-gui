#pragma once

// The Extra cores catalog of this release (parsed and validated by ExtraCoreCatalog.cpp). Curated by the project owner:
// one tested upstream version per entry, pinned to a commit, with size and SHA-256 of every file. Changing an entry means
// pinning a newer tested version (concept: _vnext/EXTRA-CORES.md, "Catalog distribution and maintenance").
// URLs are percent-encoded: the downloader refuses spaces and parentheses. Everything is installed below _Extra (own cores folder).

namespace extracores {

constexpr const char *kBuiltInCatalogJson = R"JSON({
  "entries": [
    {
      "id": "killer-instinct",
      "title": "Killer Instinct",
      "year": "1994",
      "maker": "Rare / Nintendo (Midway license)",
      "summary": "Midway's 1994 arcade fighter, as a MiSTer core.",
      "license": "GPL-3.0",
      "source": "https://github.com/MiSTer-devel/Arcade-KillerInstinct_MiSTer",
      "version": "20261119",
      "tested": "2026-12-01",
      "requirement": "Needs an SDRAM module of any size.",
      "files": [
        {
          "url": "https://raw.githubusercontent.com/MiSTer-devel/Arcade-KillerInstinct_MiSTer/3ca7a47bc514b5d0c59c70d931942da69ce0216b/releases/Arcade-KillerInstinct_20261119.rbf",
          "sha256": "13196e8d5cce87649b2c0af97d2983933758ca02c67c1e0ec5948da5d391c41c",
          "size": 4203720,
          "dest": "_Extra/cores/Arcade-KillerInstinct_20261119.rbf"
        },
        {
          "url": "https://raw.githubusercontent.com/MiSTer-devel/Arcade-KillerInstinct_MiSTer/3ca7a47bc514b5d0c59c70d931942da69ce0216b/releases/Killer%20Instinct%20%28v1.5d%29.mra",
          "sha256": "662c350823bfbe583525309db421dd4493b867c04be4763ffe6e78750dc31460",
          "size": 1868,
          "dest": "_Extra/Killer Instinct (v1.5d).mra"
        }
      ],
      "games": [
        {
          "id": "kinst",
          "title": "Killer Instinct",
          "mra": "_Extra/Killer Instinct (v1.5d).mra",
          "romZip": "kinst.zip",
          "romFolder": "games/mame",
          "diskImage": "kinst.img",
          "diskFolder": "games/kinst",
          "diskHint": "The hard disk image must be a raw .img, not a CHD. Convert it on your computer first: chdman extracthd -i kinst.chd -o kinst.img"
        }
      ],
      "notes": [
        "Original 320 x 240 video; the core offers original and wide screen aspect ratios.",
        "Character move lists as PDF can be placed in docs/kinst and are shown in the core's Help menu."
      ]
    },
    {
      "id": "killer-instinct-2",
      "title": "Killer Instinct 2",
      "year": "1996",
      "maker": "Rare / Nintendo (Midway license)",
      "summary": "Midway's 1996 arcade fighter, as a MiSTer core. Shares its core with Killer Instinct.",
      "license": "GPL-3.0",
      "source": "https://github.com/MiSTer-devel/Arcade-KillerInstinct_MiSTer",
      "version": "20261119",
      "tested": "2026-12-01",
      "requirement": "Needs an SDRAM module of any size.",
      "files": [
        {
          "url": "https://raw.githubusercontent.com/MiSTer-devel/Arcade-KillerInstinct_MiSTer/3ca7a47bc514b5d0c59c70d931942da69ce0216b/releases/Arcade-KillerInstinct_20261119.rbf",
          "sha256": "13196e8d5cce87649b2c0af97d2983933758ca02c67c1e0ec5948da5d391c41c",
          "size": 4203720,
          "dest": "_Extra/cores/Arcade-KillerInstinct_20261119.rbf"
        },
        {
          "url": "https://raw.githubusercontent.com/MiSTer-devel/Arcade-KillerInstinct_MiSTer/3ca7a47bc514b5d0c59c70d931942da69ce0216b/releases/Killer%20Instinct%202%20%28v1.4%29.mra",
          "sha256": "06a7253456c48559be300d9570604157d62903e2046dfa6101b14a57a4e82a06",
          "size": 1811,
          "dest": "_Extra/Killer Instinct 2 (v1.4).mra"
        }
      ],
      "games": [
        {
          "id": "kinst2",
          "title": "Killer Instinct 2",
          "mra": "_Extra/Killer Instinct 2 (v1.4).mra",
          "romZip": "kinst2.zip",
          "romFolder": "games/mame",
          "diskImage": "kinst2.img",
          "diskFolder": "games/kinst2",
          "diskHint": "The hard disk image must be a raw .img, not a CHD. Convert it on your computer first: chdman extracthd -i kinst2.chd -o kinst2.img"
        }
      ],
      "notes": [
        "Original 320 x 240 video; the core offers original and wide screen aspect ratios.",
        "Character move lists as PDF can be placed in docs/kinst2 and are shown in the core's Help menu."
      ]
    }
  ]
})JSON";

}  // namespace extracores
