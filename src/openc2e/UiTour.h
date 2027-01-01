#pragma once

// Developer aid: OPENC2E_UI_TOUR=FILE opens the program's windows by itself,
// one after another, and takes a picture of each (scripts/language_pictures.py
// writes such files, for every window and tab, in any language). It counts
// frames, not world ticks, so it also works in menus, which stop the world,
// and before a world is open. One step a line:
//   kit ID [PAGE]     a kit, at a page (as the director's cue)
//   help TOPIC        the Help at a topic, by its English title ("TOPIC|WORDS":
//                     with those searched for)
//   kits off          every kit closed
//   press TEXT        a click on the text shown, given in English (a button,
//                     menu, or tab; the frontmost if it is there more than
//                     once; "TEXT #2": the second in that window; "TEXT*": what begins with it); waits for
//                     it up to two seconds; the window can be a kit's or a menu's
//   rpress TEXT       a right click
//   hover TEXT        the pointer rests on it (for its tooltip)
//   point X Y         the pointer rests there
//   sweep             the pointer visits everything in the front window, so
//                     that every tooltip has been shown once ("sweep 60": at
//                     most 60 places; "sweep NAME": the window of that name)
//   close             every menu, list, and question closed
//   x                 the front window's close button pressed
//   away              the pointer off the window
//   key esc           a key: esc, enter, tab, or comma
//   type TEXT         letters typed
//   say TEXT          the hand says it, beside the chosen creature
//   slap, tickle      the hand's touch on the chosen creature
//   size W H          the game's window made that size
//   folder PATH       PATH chosen for the player's files (Preferences > Files)
//   freeze            the chosen creature in the cryo cabinet, for the Cryolab
//   (with OPENC2E_UI_TOUR_TEXTS=1, "shot" also writes FILE.txt: each text
//   drawn, its window, and its place)
//   wait N            N frames
//   shot FILE.bmp     a picture
//   quit
// What could not be done is printed ("* Tour: ...").

namespace UiTour {

// before each frame
void tick();

} // namespace UiTour
