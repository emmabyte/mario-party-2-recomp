**New:**

- **2D Backgrounds** (Graphics): in widescreen, the 2D pictures behind the menus, a board's opening and the results screens now fill the window instead of sitting at 4:3 with black bars at the sides, zoomed in with a little of their top and bottom cut off. Set it to Original (4:3) to see the whole picture as before. Minigames, boards, the logos and the title are left as they were ([#252](https://github.com/n64hub/mario-party-2-recomp/pull/252), by clintosfan).

**Fixed:**

- **A board's 2D backgrounds** (the picture behind its opening with the host and its turn order) were drawn half a game pixel right of centre, as the game itself draws them: in a widescreen window a black strip ran down the picture's left edge beside the bar, which was 2 pixels wider than the right one at 1280x720. They are now drawn centred and to both edges.
