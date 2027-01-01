# About this fork

This is the MekBits fork of [jrad7/mod-dungeon-clear](https://github.com/jrad7/mod-dungeon-clear).
The branch `mekbits` is his module plus the changes below. Our server builds from it.

Use the original module if you do not need these changes. Report a problem to the original project
only if it also happens there.

## What is different

| Change | Why | Upstream |
|---|---|---|
| Blackwing Lair: Firemaw's three packs are pulled one at a time into Broodlord's room | Firemaw walks through the room his packs stand in and joins the fight | [#96](https://github.com/jrad7/mod-dungeon-clear/pull/96) at `6f8501c`, open |
| Blackwing Lair: the raid gathers behind the wall and the run pauses before Firemaw | The player decides when the boss is pulled | [#97](https://github.com/jrad7/mod-dungeon-clear/pull/97) at `85bea51`, open |
| Bots do not loot from a fixed camp while the pack lives | A corpse draws a bot out of the camp and into the next mobs | [#95](https://github.com/jrad7/mod-dungeon-clear/pull/95) at `834a911`, open |
| Blackwing Lair: the first Death Talon pack is fought down the long hall | A charge can throw bots into the second pack | Not sent |
| Blackwing Lair: Flamegor is fought at the foot of Ebonroc's stairs | Three Wyrmguards stand behind him | Not sent |
| `dc fast`: a fast mode for one run | The player can choose speed for one run without changing the server's settings. It never makes a setting slower, and the party still stops when a healer is at 20 % mana | [#78](https://github.com/jrad7/mod-dungeon-clear/pull/78) at `7065f30`, open |
| A pull camp is measured against the mobs on its own floor, and the camp of the last pull is not used again when it is closer to the target than the tank is | A camp could be placed beside a pack that the pull did not count | [#88](https://github.com/jrad7/mod-dungeon-clear/pull/88) at `cfccacf`, open |
| Upper Blackrock Spire: a new run starts past the bosses that are dead, and opens the Dragonspine Door first when it is shut | The run walked back to doors and events it had finished | [#93](https://github.com/jrad7/mod-dungeon-clear/pull/93) at `df490e0`, open |
| Upper Blackrock Spire: `dc on ubrs` starts and fights Solakar Flamewreath | The event was not part of a run | Not sent |
| Trial of the Champion: the module reads the core's current instance-data slots | It read Paletress one slot too high, so bots kept attacking her while her shield was up | [#99](https://github.com/jrad7/mod-dungeon-clear/pull/99) at `d3a4945`, open |
| Temple of Ahn'Qiraj: the two Obsidian Eradicators are tagged from the lower floor, clear of Skeram, and the Brainwasher pack is pulled back to a camp | Skeram or the Bug Trio joined the trash fight | Not sent |
| Temple of Ahn'Qiraj: Ouro is read from his own boss-state slot | The run read C'Thun's slot, so it never saw Ouro die | [#98](https://github.com/jrad7/mod-dungeon-clear/pull/98), open. The same fix; upstream's version has a stronger test |
| `dc go` accepts any number | A very long number crashed the server | Not sent |

The commit in the last column is the version of the pull request that is in `mekbits`. When the pull
request gets new commits, take them here too and change the commit in the table.

## Rules for changes

- A change goes into `mekbits` through a pull request, and it adds, changes or removes its row in
  the table.
- A fix that is useful to everyone is also sent to the original project.
- Upstream is merged into `mekbits`, never rebased, because servers pin commits of this branch.
  Merge every pull request with a merge commit: a squash loses the link to upstream's history.
- When upstream merges one of our changes, take the upstream version and remove the row.
- The unit tests need a full AzerothCore source tree with this module and mod-playerbots in
  `modules/`. Run `bash t/run_tests.sh` there.

## Get the newest upstream version

```bash
git remote add upstream https://github.com/jrad7/mod-dungeon-clear.git
git fetch upstream
git switch -c sync/upstream mekbits
git merge upstream/master
git push origin sync/upstream
```

Then open a pull request into `mekbits` in this repository.
