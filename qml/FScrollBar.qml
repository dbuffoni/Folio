import QtQuick
import QtQuick.Controls

// Vertical/horizontal scroll bar that stays visible whenever the content is larger than the view (the default one hides itself,
// which left clipped panels and dialogs looking cut off).
ScrollBar {
    policy: size < 1.0 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
}
