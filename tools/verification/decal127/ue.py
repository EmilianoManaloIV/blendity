# SPDX-License-Identifier: GPL-2.0-or-later
"""Attach an observer to a scratch copy of the joined receiver's loopback harness."""
from pathlib import Path
import sys
root=Path(sys.argv[1]).resolve()
tests=root/'Plugins/BlendityLiveLink/Source/BlendityLiveLink/Private/Tests'
origin=(tests/'BlendityJoinedReceiverTest.cpp').read_text()
prefix=origin.split('const std::string Bind =')[0].replace('FBlendityJoinedReceiver','FDecalReceiver1640').replace('Blendity.LiveLink.JoinedReceiver','Blendity.LiveLink.DecalReceiver1640')
prefix=prefix.replace('#include "Editor.h"','#include "Editor.h"\n#include "Engine/Texture2D.h"\n#include "Materials/MaterialInstanceDynamic.h"\n#include "Misc/FileHelper.h"\n#include "MeshDescription.h"')
(tests/'DecalReceiver1640.cpp').write_text(prefix+Path(__file__).with_name('decal.inl').read_text())
