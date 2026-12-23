/* PC stand-in for the text functions that the installer uses. */
#pragma once
#define os_ClrHome() ((void)0)
#define os_NewLine() ((void)0)
#define os_PutStrFull(text) ((void)(text))
