# THUG2 menu font

Anton Regular 3.000 comes from [Murat Karibay’s Cyrillic fork](https://github.com/MuratKaribay/AntonFont/tree/fd0cd06f2bc9602757fe3065e33772ab3b9b7b7f). The font and OFL.txt are unmodified. [ThpsFonts](https://github.com/DCxDemo/ThpsFonts#tony-hawks-underground-2) identifies the original menu face as vertically stretched Compacta. Anton is a substitute.

The Mac build and iPad packaging run tools/bake-menu-font.swift on the host. The game reads the resulting ru-small.fnt in Russian mode. It uses 4× texels with original Latin advances, line metrics and special symbols. The generated page contains original game data and belongs in the local build output only.

Use THUG2_UI_LANGUAGE=ru to test. Set THUG2_MENU_FONT=legacy to compare with the earlier bitmap. If data was installed after CMake configuration, reconfigure the Mac build. For another compatible font with Russian glyphs, set the Mac CMake cache entry menu_ttf to its absolute path or the iPad packaging variable THUG2_MENU_TTF. Check the font license and include its notices when packaging.
