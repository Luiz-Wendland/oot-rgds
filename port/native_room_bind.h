/* Keep calls from the original room renderer interposable, including
 * calls between functions defined in the same translation unit. */
#pragma weak Room_RequestNewRoom
#pragma weak Room_SetupFirstRoom
#pragma weak Room_DecodeJpeg
#pragma weak Room_DrawBackground2D
/* The discarded weak background implementation assigns a pointer directly
 * to the guest u32 field. The strong implementation checks it explicitly. */
#pragma GCC diagnostic warning "-Wint-conversion"
