#!/usr/bin/env python3
"""Write the signed autorun folder around a built rmplr.so.

The device runs autorun.sh only when autorun.check is
sha256(autorun.json + autorun.sh + the firmware salt).
"""

import hashlib
import json
import pathlib
import shutil
import sys

SALT = b"f7bed1c9-7e90-4731-9194-c996666b4331"
ROOT = pathlib.Path(__file__).resolve().parent
SCRIPT = ROOT / "autorun.sh"
SO = pathlib.Path(sys.argv[1])
DEST = pathlib.Path(sys.argv[2])

DEST.mkdir(parents=True, exist_ok=True)
shutil.copyfile(SCRIPT, DEST / "autorun.sh")
(DEST / "autorun.sh").chmod(0o755)
shutil.copyfile(SO, DEST / "rmplr.so")
(DEST / "rmplr.so").chmod(0o755)
(DEST / "autorun.json").write_text(
    json.dumps(
        {
            "value0": {
                "scripts": [
                    {
                        "path": "autorun.sh",
                        "askQuestion": False,
                        "message": "Start RmPLR?",
                        "yesButtonText": "Start",
                        "noButtonText": "Cancel",
                    }
                ],
                "files": [],
            }
        },
        indent=2,
    )
    + "\n"
)
blob = (DEST / "autorun.json").read_bytes() + (DEST / "autorun.sh").read_bytes() + SALT
(DEST / "autorun.check").write_text(hashlib.sha256(blob).hexdigest())
print(DEST)
