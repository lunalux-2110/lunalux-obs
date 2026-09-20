/*
 * LunaLux OBS — the interface setting, normalized to a kernel name.
 * Copyright (C) 2026 the LunaLux 2110 project
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#pragma once

#include <stddef.h>

/*
 * The interface picker is `OBS_COMBO_TYPE_EDITABLE` (N-02): an operator can
 * type a name or address the enumeration did not offer, which is a real
 * affordance and the reason the combo is editable rather than a plain list.
 * The cost is OBS's own contract for that combo type — it stores whatever
 * text is *showing*, not the chosen item's value — so a picked entry
 * round-trips through settings as `"en5 — 10.0.0.100 · MTU 1500 · up"`, not
 * `"en5"`, and the FFI has no interface by that decorated name.
 *
 * This takes the kernel name (or a hand-typed name/address, which has no
 * space in it to begin with) off the front of whatever is stored. Normalizing
 * on read, rather than switching the combo to a plain list, also heals an
 * `output.json` a previous build already wrote a decorated label into — the
 * bug is fixed for existing files in the field, not just new ones.
 *
 * Returns NULL for an empty or all-whitespace `raw` (settings' own way of
 * saying "let the kernel route") or for a token too long for `scratch`;
 * otherwise returns `scratch`, NUL-terminated.
 */
const char *lunalux_normalize_interface(const char *raw, char *scratch, size_t len);
