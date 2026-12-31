package dev.gl.browser;

import static dev.gl.browser.CarouselGesture.*;
import static dev.gl.browser.CarouselGesture.Axis.*;

/** Run on the JVM with assertions enabled. */
public final class CarouselGestureTest {
    public static void main(String[] args) {
        assert axis(3, -6, 12, true) == WAIT;
        assert axis(80, -45, 12, true) == PAGE;
        assert axis(-80, -45, 12, true) == PAGE;
        assert axis(80, -80, 12, true) == IGNORE;
        assert axis(8, 160, 12, true) == IGNORE;
        assert axis(0, -160, 12, false) == IGNORE;
        assert axis(10, -160, 12, true) == LIFT;
        assert !dismiss(0, -40, -2500, 900, 2);
        assert !dismiss(0, -180, -250, 900, 2);
        assert !dismiss(300, -320, -2400, 900, 2);
        assert !dismiss(0, -300, 1800, 900, 2);
        assert dismiss(0, -300, 0, 900, 2);
        assert dismiss(10, -150, -2600, 900, 2);
        assert target(2, 1.8f, 0, 5) == 2;
        assert target(2, 1.6f, 0, 5) == 1;
        assert target(2, 2.1f, 3, 5) == 3;
        assert target(2, 1.1f, -8, 5) == 1;
        assert target(0, -.2f, -3, 5) == 0;
        assert target(4, 4.2f, 3, 5) == 4;
        assert target(0, .35f, 8, 1) == 0;
    }
}
