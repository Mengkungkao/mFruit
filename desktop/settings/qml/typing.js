.pragma library
// What a key types: its text, or nothing for a key that does something else
// or is part of a shortcut. For lists beside a search field: typing searches,
// without the field having the keyboard, and on a touch screen the on-screen
// keyboard, before anybody asked for it.
function typed(event) {
    if (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
        return "";
    const code = event.text.length > 0 ? event.text.charCodeAt(0) : 0;
    return code > 0x20 && code !== 0x7f ? event.text : "";
}

// Puts it into the search field, and the keyboard with it. True when it did.
function search(event, field) {
    const text = typed(event);
    if (text === "" || field.activeFocus)
        return false;
    field.forceActiveFocus();
    field.insert(field.length, text);
    return true;
}
