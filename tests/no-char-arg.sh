#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# QString::arg() with a char array or a const char * builds on Qt 6.9 and
# later even with QT_NO_CAST_FROM_ASCII (it takes a QAnyStringView), but not
# on Qt 6.8 (Debian 13, Plasma 6.6 LTS; timepiece#125, pie-engine#100). So
# Arch's CI catches what a plain look at the sources can: a string literal,
# or char data (qPrintable, qUtf8Printable, data(), constData(), toUtf8(),
# toLatin1(), toLocal8Bit(), c_str()), as an argument of arg(). A char *
# variable it cannot tell from a QString: Debian 13's build has the last word.
#
#   no-char-arg.sh <source dir>       every C++ file under src and tests
#   no-char-arg.sh -f <file>...       these files only
if [ "$1" = -f ]; then
    shift
else
    set -- $(find "$1/src" "$1/tests" -name '*.cpp' -o -name '*.h' | sort)
fi
found=$(grep -nHE '\.arg\([[:space:]]*"|\.arg\([^();]*,[[:space:]]*"|\.arg\([^();]*(qPrintable|qUtf8Printable)\(|\.arg\([^();]*\.(data|constData|toUtf8|toLatin1|toLocal8Bit|c_str)\(\)' "$@")
if [ -n "$found" ]; then
    echo "QString::arg() given char data, which Qt 6.8 does not build with QT_NO_CAST_FROM_ASCII;"
    echo "use u\"\"_s, QStringLiteral, QLatin1StringView or a QString:"
    echo "$found"
    exit 1
fi
echo "no char data given to QString::arg() in $# files"
