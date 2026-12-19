# Aurium OS App Exception — version 1.0

> This English text is the reference version. A Portuguese translation is in `EXCECAO-APPS.md`; if the two differ, this text prevails.

Copyright (C) <YEAR> <COPYRIGHT HOLDER NAME>

Aurium OS is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

In addition, as permitted by section 7 of the GNU GPL version 3, the copyright holder grants the following **additional permission**:

## 1. Definitions

- **"System"** means Aurium OS, including its core, the embedded Lua interpreter and the libraries distributed with the System.
- **"Public API"** means the functions, modules and events that the System's Lua interpreter makes available to apps, as described in the official Aurium OS developer documentation, including the lifecycle functions (`on_start`, `on_suspend`, `on_resume`, `on_close`) and the manifest format (`manifest.json`).
- **"Aurium App"** means a program that meets **all** of the following conditions:
  1. it is written entirely in **Lua**, accompanied only by data files (images, sounds, text, translations, manifest);
  2. it is run by the System's Lua interpreter;
  3. it interacts with the System **only** through the Public API;
  4. it does not contain, copy or modify any source code or object code of the System.

  The following are **not** Aurium Apps: native modules (written in C, C++ or any other compiled language) loaded by the System, modified versions of the System, and programs that incorporate any part of the System.

## 2. Permission

You may create, copy, distribute, sell and license Aurium Apps under **terms of your choice**, including proprietary licenses. An Aurium App being run by the System, or using the Public API, does **not** make it a work based on the System for the purposes of the GNU GPL.

## 3. What this exception does not change

- The System itself remains under the GNU GPL version 3 or any later version. Anyone who modifies or distributes the System, in whole or in part, must still comply with the GPL.
- This exception grants no rights to the "Aurium OS" trademark.
- This exception does not exempt an Aurium App from the signing, permission and publishing rules of the official store. Those are technical rules of the System, not license terms.

## 4. Modified versions of the System

If you modify the System, you may extend this exception to your version, but you are not obliged to do so. If you do not wish to, delete this exception statement from your version.
