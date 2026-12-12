# fkSettings for Worms 2
 Extends the frontend of Worms 2. Features are listed in [W2-Plus](https://github.com/Carlmundo/W2-Plus#readme).

## Larger colour maps

Install the matching `fkSettings.dll`, `wkExtendedOptions.dll` and W2-Render `ddraw.dll` in the game folder on each player's machine. In **Select Level → Import**, choose a Worms 2 `.dat` terrain file from `Levels\Import`. The maximum size is **15360 × 5568 pixels**, 64 times the area of a standard map.

Custom dimensions range from 640 × 480 to 15360 × 5568, with both dimensions in multiples of 8 pixels. Use an 8-bit indexed foreground, two full-size 1-bit masks and a final 1-bit mask at one eighth of each dimension. The file limit is 128 MiB. The frontend unpacks compressed layers for the engine and preserves the installed source file.
