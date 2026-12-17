# How inventory is hosted
Figure out the order in terms of increasing cout 1 till 34 and
the last one being birch button

# query protocol
we can use /list cmd
or enable-query=true in server.propertiesto use queries
u can try tht too

# .dat files
The server writes player data through its built-in NBT serialization logic.
When a player logs out or the server saves, the server packs the player
object's fields (position, inventory list, health values, etc.) into an NBT Compound tag
in memory, then compresses it with GZip and writes it to the <uuid>.dat file.


Inventory: [
    {
      count: 28,
      Slot: 0b,
      id: "minecraft:oak_log"
    },
    {
      count: 29,
      Slot: 1b,
      id: "minecraft:oak_log"
    },
    {
      count: 30,
      Slot: 2b,
      id: "minecraft:oak_log"
    },
    {
      count: 31,
      Slot: 3b,
      id: "minecraft:oak_log"
    },
    {
      count: 32,
      Slot: 4b,
      id: "minecraft:oak_log"
    },
    {
      count: 33,
      Slot: 5b,
      id: "minecraft:oak_log"
    },
    {
      count: 33,
      Slot: 6b,
      id: "minecraft:oak_log"
    },
    {
      count: 34,
      Slot: 7b,
      id: "minecraft:oak_log"
    },
    {
      count: 1,
      Slot: 8b,
      id: "minecraft:birch_button"
    },
    {
      count: 1,
      Slot: 9b,
      id: "minecraft:oak_log"
    },
    {
      count: 2,
      Slot: 10b,
      id: "minecraft:oak_log"
    },
    {
      count: 3,
      Slot: 11b,
      id: "minecraft:oak_log"
    },
    {
      count: 4,
      Slot: 12b,
      id: "minecraft:oak_log"
    },
    {
      count: 5,
      Slot: 13b,
      id: "minecraft:oak_log"
    },
    {
      count: 6,
      Slot: 14b,
      id: "minecraft:oak_log"
    },
    {
      count: 7,
      Slot: 15b,
      id: "minecraft:oak_log"
    },
    {
      count: 8,
      Slot: 16b,
      id: "minecraft:oak_log"
    },
    {
      count: 9,
      Slot: 17b,
      id: "minecraft:oak_log"
    },
    {
      count: 10,
      Slot: 18b,
      id: "minecraft:oak_log"
    },
    {
      count: 11,
      Slot: 19b,
      id: "minecraft:oak_log"
    },
    {
      count: 12,
      Slot: 20b,
      id: "minecraft:oak_log"
    },
    {
      count: 13,
      Slot: 21b,
      id: "minecraft:oak_log"
    },
    {
      count: 14,
      Slot: 22b,
      id: "minecraft:oak_log"
    },
    {
      count: 15,
      Slot: 23b,
      id: "minecraft:oak_log"
    },
    {
      count: 16,
      Slot: 24b,
      id: "minecraft:oak_log"
    },
    {
      count: 17,
      Slot: 25b,
      id: "minecraft:oak_log"
    },
    {
      count: 18,
      Slot: 26b,
      id: "minecraft:oak_log"
    },
    {
      count: 19,
      Slot: 27b,
      id: "minecraft:oak_log"
    },
    {
      count: 20,
      Slot: 28b,
      id: "minecraft:oak_log"
    },
    {
      count: 21,
      Slot: 29b,
      id: "minecraft:oak_log"
    },
    {
      count: 22,
      Slot: 30b,
      id: "minecraft:oak_log"
    },
    {
      count: 23,
      Slot: 31b,
      id: "minecraft:oak_log"
    },
    {
      count: 24,
      Slot: 32b,
      id: "minecraft:oak_log"
    },
    {
      count: 25,
      Slot: 33b,
      id: "minecraft:oak_log"
    },
    {
      count: 26,
      Slot: 34b,
      id: "minecraft:oak_log"
    },
    {
      count: 27,
      Slot: 35b,
      id: "minecraft:oak_log"
    }
  ],
