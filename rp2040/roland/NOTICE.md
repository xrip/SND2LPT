# LA32 synthesis credits

The SND2LPT Roland engine is a native C and ARMv6-M port of algorithms in
[Munt mt32emu](https://github.com/munt/munt) and the
[PicoFaceCM port](https://github.com/Michi71/PicoVintageSynthCollection/tree/d38c8bf56908c7ce8ed26f06d7e5c6f6995d47a7/instruments/PicoFaceCM/mt32emu).
The references supply the LA32 integer arithmetic, envelope and pitch models,
PCM bit order, instrument layout, allocation rules and reverb parameters.
The [GNU LGPL version 2.1 or later](COPYING.LESSER.txt) applies to the derived
synthesis code. Munt credits Mok for analysis of the original hardware.

- Copyright (C) 2003, 2004, 2005, 2006, 2008, 2009 Dean Beeler, Jerome Fisher
- Copyright (C) 2011–2026 Dean Beeler, Jerome Fisher, Sergey V. Mikayev

The ROM converter uses the maps in Munt and the table generation method of
[Michi71's PicoFaceCM](https://github.com/Michi71/PicoVintageSynthCollection/blob/d38c8bf56908c7ce8ed26f06d7e5c6f6995d47a7/tools/cm_extract/cm_make_tables.py)
(copyright 2026 Michi71, GPL-3.0-or-later). See the [project license](../../LICENSE).

The source tree contains no Roland ROMs. Keep converted banks and UF2 files
that contain them local.
