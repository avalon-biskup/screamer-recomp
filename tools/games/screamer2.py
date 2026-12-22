# Hooks and patches, keyed by link address.
from common import *
# 130 Glide import thunks of 5 bytes, bound by the names in the table that follows them
HOOKS = {0xf064c+i*5: f'glide_call({i});return;' for i in range(130)}       # function entry -> C run when it is entered (RET(4) there replaces the function)
HOOKS |= {0x54d2c: 'set_view();', 0x4c464: 'hud_begin();', 0x34954: 'if(view_call(0))RET(4);', 0x4f658: 'if(view_call(1))RET(4);'}
PATCHES = {}     # instruction -> function(C) -> C
# Widescreen: the 3D view is `wx` pixels wider on each side (wx = 0: the original). See NOTES.md.
patch(PATCHES, [0xd0c5e,0xd0d97,0xd0ff2,0xd112e,0xd1930,0xd19bb,0xd1b1c,0xd1bb2,0xd6cb0,0xd6dbd,0xd6fd0,0xd70e0], '0x13fu', '(0x13fu+wx)')     # projection centre
patch(PATCHES, [0x7c548,0x7c64c], '0x13f0000u', '(0x13f0000u+(wx<<16))')
patch(PATCHES, [0xcc039,0xcc088,0xcc27f,0xcc29e,0xcfe19,0xcfe68,0xd005d,0xd007c,0xd0679,0xd06c8,0xd08bd,0xd08dc,0xd1d18,0xd1d6c,0xd1da4,0xd1f9b,0xd1fbc,0xd20f0,0xd2110,0xd4249,0xd4298,0xd448d,0xd44ac,0xd4aa9,0xd4af8,0xd4ced,0xd4d0c,0xd7315,0xd7360,0xd7619,0xd7638,0xd7bb9,0xd7c08,0xd7dfd,0xd7e1c], '0x27e0000u', '(0x27e0000u+(wx<<17))')    # right edge, packed
patch(PATCHES, [0xd1d5c,0xd1d94], '0x27eu', '(0x27eu+2*wx)')
patch(PATCHES, [0xe0f9a], '0x27fu', '(0x27fu+2*wx)')                       # 2D polygon clipper
patch(PATCHES, [0xcd3d1,0xcd51e], '0x9fcu', '(0x9fcu+8*wx)')               # right edge of the sky (entry 639 of the x table)
frustum(PATCHES, [0x7bb9d,0x7bbc2,0x7bd84,0x7bda9], [0x7bba2,0x7bbc7,0x7bd89,0x7bdae], [0x7bbbc,0x7bbbf,0x7bbe2,0x7bbe5,0x7bda3,0x7bda6,0x7bdc9,0x7bdcc])
before(PATCHES, 0x519b5, 'idle(0x519eau+0x400000u,2);')      # the program waits here for its next step
before(PATCHES, 0x50c6d, 'tw_tick(r32(0x519eau+0x400000u));')
LABELS = ()      # extra labels for gotos in PATCHES
ENTRIES = ()     # entry points the search does not find
NOENTRY = ()     # data that looks like code
DS_DYN = [(0xbc000, 0xf1000)]      # address ranges where DS is not the flat selector
mixer(PATCHES, 0xe4bec)
before(PATCHES, 0x7a87e, 'exact();')     # a part has just been projected
HOOKS[0x3a0a0] = 'pad_in();'; before(PATCHES, 0x3a276, 'pad_out();')     # keys and game port -> the six values the car obeys
