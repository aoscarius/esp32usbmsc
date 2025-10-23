// FATUtils.h
// @author Oscar Castello (aoscarius+git@gmail.com)
#pragma once

#include <Arduino.h>

String to83Filename(const String& input) {
    String namePart;
    String extPart;

    int dotIndex = input.lastIndexOf('.');
    if (dotIndex >= 0) {
        namePart = input.substring(0, dotIndex);
        extPart = input.substring(dotIndex + 1);
    } else {
        namePart = input;
    }

    // Replace spaces and dots with underscores
    namePart.replace(" ", "_");
    namePart.replace(".", "_");
    extPart.replace(" ", "_");
    extPart.replace(".", "_");

    // Limit length
    if (namePart.length() > 8) namePart = namePart.substring(0, 8);
    if (extPart.length() > 3) extPart = extPart.substring(0, 3);

    // Convert to uppercase for FAT compatibility
    namePart.toUpperCase();
    extPart.toUpperCase();

    if (extPart.length() > 0) {
        return namePart + "." + extPart;
    } else {
        return namePart;
    }
}

// Converts from FAT 8.3 filename to a "normal" filename
// (here it just makes everything lowercase and keeps underscores instead of spaces/dots)
String from83Filename(const String& input) {
    String out = input;
    out.toLowerCase();

    // Inverse mapping (underscore used instead of spaces/dots)
    // We cannot know if the original was a space or a dot,
    // so we keep underscore as a "neutral" character.
    // If you want, you could map underscore -> space.
    out.replace("_", "_");

    return out;
}
