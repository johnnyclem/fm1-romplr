Daisy Pod Rompler — SD CARD CONTENTS
====================================
Copy EVERYTHING inside THIS folder to the ROOT of a FAT32 MicroSD card.

Required layout on the card (what you should see at card root):
  patches/
    bank.txt          <--- master patch list
    some_patch_name/
      patch.txt       <--- each instrument definition
  samples/
    ... wav files ...

Do NOT nest this folder (wrong: /Rompler_SD_CARD/patches on card).
Right: /patches and /samples at the top of the card.

After copy: eject card, insert in Pod, power cycle.
