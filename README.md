修改了clock.c文件，然后可以N×900ms显示实时内容

/etc/jwm/jwm_zz.sh

#!/bin/bash
set -euo pipefail

OUT="/etc/jwm/jwm_zz"


# 第 1 字节固定为 N×900ms 重新加载第2个字节开始的内容输出到@ZZ@上
printf '\x50' > "$OUT"

# 第 2 字节开始写入 date 输出
date >> "$OUT"

.jwmrc
“<Clock format="%m-%d %H:%M:%S    @ZZ@"/>  ”







JWM (Joe's Window Manager)
==============================================================================

JWM is a light-weight window manager for the X11 Window System.

Requirements
------------------------------------------------------------------------------
To build JWM you will need a C compiler (gcc works), X11, and the
"development headers" for X11 and Xlib.
If available and not disabled at compile time, JWM will also use
the following libraries:

 - cairo and librsvg2 for SVG icons and backgrounds.
 - pango (with the xft backend) for text layout.
 - libjpeg for JPEG icons and backgrounds.
 - libpng for PNG icons and backgrounds.
 - libXext for the shape extension.
 - libXrender for the render extension.
 - libXmu for rounded corners.
 - libXinerama for multiple head support.
 - libXpm for XPM icons and backgrounds.

Installation
------------------------------------------------------------------------------

 0. For building from the git repository, run "./autogen.sh".
 1. Run "./configure --help" for configuration options.
 2. Run "./configure [options]"
 3. Run "make" to build JWM.
 4. Run "make install" to install JWM.  Depending on where you are installing
    JWM, you may need to perform this step as root ("sudo make install").

License
------------------------------------------------------------------------------
See LICENSE for license information.

For more information see http://joewing.net/projects/jwm/
