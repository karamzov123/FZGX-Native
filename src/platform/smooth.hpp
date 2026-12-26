// Pictures between the game's 60 a second: the same drawing commands again, with every object on its way from where it was.
#pragma once

namespace smooth {
void begin_frame();             // the game starts to draw
void drawing(const void* list); // a display list is about to be drawn with the matrices loaded last
int end_frame();                // everything is drawn: how many more pictures to show, or -1 to not even show this one
bool draw_again(int picture);   // false: it would come too late
void wait(int picture);         // until its time
} // namespace smooth
