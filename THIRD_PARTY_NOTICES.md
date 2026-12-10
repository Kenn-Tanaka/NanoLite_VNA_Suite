# Third-Party Notices — NanoLite VNA Suite

**NanoLite VNA Suite** (`NanoLiteVNA.exe` and `NanoLiteVNA_MCP.exe`) is distributed under the **MIT License** (`Copyright (c) 2026 Kenichiro Tanaka`; see [LICENSE](LICENSE)).

The compiled standalone Windows executables statically link unmodified third-party open-source libraries and runtime components listed below, each of which permits static linking and binary distribution under the MIT License subject to the following copyright and attribution notices.

---

## 1. wxWidgets 3.2.6 (wxWindows Library Licence, Version 3.1)

Copyright (c) 1998-2024 Julian Smart, Robert Roebling, Vadim Zeitlin et al.

`NanoLiteVNA.exe` links statically against unmodified wxWidgets 3.2.6 (`wxbase`, `wxcore`, `wxhtml`).  
Under **Exception Notice Clause 2 of the wxWindows Library Licence, Version 3.1**, binary object code versions of works based on the Library may be used, copied, linked, modified, and distributed under the distributor's own terms:

> 1. As a special exception, the copyright holders of this library give permission for additional uses of the text contained in this release of the library as licenced under the wxWindows Library Licence, applying either version 3.1 of the Licence, or (at your option) any later version of the Licence as published by the copyright holders of version 3.1 of the Licence document.
> 2. The exception is that you may use, copy, link, modify and distribute under your own terms, binary object code versions of works based on the Library.

Full license text: <https://www.wxwidgets.org/about/licence/>

---

## 2. Independent JPEG Group's JPEG Software (`wxjpeg`)

**This software is based in part on the work of the Independent JPEG Group.**

Copyright (C) 1991-2020, Thomas G. Lane, Guido Vollbeding. All Rights Reserved except as specified in the IJG README.

---

## 3. LibTIFF (`wxtiff`)

```text
Copyright (c) 1988-1997 Sam Leffler
Copyright (c) 1991-1997 Silicon Graphics, Inc.

Permission to use, copy, modify, distribute, and sell this software and
its documentation for any purpose is hereby granted without fee, provided
that (i) the above copyright notices and this permission notice appear in
all copies of the software and related documentation, and (ii) the names of
Sam Leffler and Silicon Graphics may not be used in any advertising or
publicity relating to the software without the specific, prior written
permission of Sam Leffler and Silicon Graphics.

THE SOFTWARE IS PROVIDED "AS-IS" AND WITHOUT WARRANTY OF ANY KIND,
EXPRESS, IMPLIED OR OTHERWISE, INCLUDING WITHOUT LIMITATION, ANY
WARRANTY OF MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.

IN NO EVENT SHALL SAM LEFFLER OR SILICON GRAPHICS BE LIABLE FOR
ANY SPECIAL, INCIDENTAL, INDIRECT OR CONSEQUENTIAL DAMAGES OF ANY KIND,
OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS,
WHETHER OR NOT ADVISED OF THE POSSIBILITY OF DAMAGE, AND ON ANY THEORY OF
LIABILITY, ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE
OF THIS SOFTWARE.
```

---

## 4. Expat XML Parser (`wxexpat`)

```text
Copyright (c) 1998-2000 Thai Open Source Software Center Ltd and Clark Cooper
Copyright (c) 2001-2019 Expat maintainers

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be included
in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

---

## 5. Regular Expression Library (`wxregexu` — Henry Spencer / Tcl)

```text
Copyright (c) 1998, 1999 Henry Spencer. All rights reserved.

This software is copyrighted by the Regents of the University of
California, Sun Microsystems, Inc., Scriptics Corporation, ActiveState
Corporation and other parties. The following terms apply to all files
associated with the software unless explicitly disclaimed in
individual files.

The authors hereby grant permission to use, copy, modify, distribute,
and license this software and its documentation for any purpose, provided
that existing copyright notices are retained in all copies and that this
notice is included verbatim in any distributions. No written agreement,
license, or royalty fee is required for any of the authorized uses.
Modifications to this software may be copyrighted by their authors
and need not follow the licensing terms described here, provided that
the new terms are clearly indicated on the first page of each file where
they apply.

IN NO EVENT SHALL THE AUTHORS OR DISTRIBUTORS BE LIABLE TO ANY PARTY
FOR DIRECT, INDIRECT, SPECIAL, INCIDENTAL, OR CONSEQUENTIAL DAMAGES
ARISING OUT OF THE USE OF THIS SOFTWARE, ITS DOCUMENTATION, OR ANY
DERIVATIVES THEREOF, EVEN IF THE AUTHORS HAVE BEEN ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.

THE AUTHORS AND DISTRIBUTORS SPECIFICALLY DISCLAIM ANY WARRANTIES,
INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE, AND NON-INFRINGEMENT. THIS SOFTWARE
IS PROVIDED ON AN "AS IS" BASIS, AND THE AUTHORS AND DISTRIBUTORS HAVE
NO OBLIGATION TO PROVIDE MAINTENANCE, SUPPORT, UPDATES, ENHANCEMENTS, OR
MODIFICATIONS.

GOVERNMENT USE: If you are acquiring this software on behalf of the
U.S. government, the Government shall have only "Restricted Rights"
in the software and related documentation as defined in the Federal
Acquisition Regulations (FARs) in Clause 52.227.19 (c) (2). If you
are acquiring the software on behalf of the Department of Defense, the
software shall be classified as "Commercial Computer Software" and the
Government shall be have only "Restricted Rights" as defined in Clause
252.227-7013 (c) (1) of DFARs. Notwithstanding the foregoing, the
authors grant the U.S. Government and others acting in its behalf
permission to use and distribute the software in accordance with the
terms specified in this license.
```

---

## 6. libpng (`wxpng`) & zlib (`wxzlib`)

- **libpng** (PNG Reference Library License v2): Copyright (c) 1995-2019 The PNG Reference Library Authors, Cosmin Truta, Glenn Randers-Pehrson, Andreas Dilger, Guy Eric Schalnat, Group 42, Inc.
- **zlib** (zlib License): Copyright (C) 1995-2022 Jean-loup Gailly and Mark Adler.

---

## 7. MinGW-w64 Runtime, `winpthreads` & GCC Runtime Libraries

- **GCC Runtime Libraries (`libgcc`, `libstdc++`)**: Compiled with unmodified MinGW-w64 GCC under the **GCC Runtime Library Exception, Version 3.1** (Copyright (C) Free Software Foundation, Inc.), which grants permission to propagate Target Code produced by an Eligible Compilation Process under terms of the distributor's choice.
- **MinGW-w64 CRT & `winpthreads`**:
  - `mingw-w64-crt`: Public Domain / Zope Public License (ZPL) 2.1.
  - `winpthreads`: MIT / 3-Clause BSD License — Copyright (c) 2011-2024 mingw-w64 project contributors; parts Copyright (c) 2010 Lockless Inc. All rights reserved.
