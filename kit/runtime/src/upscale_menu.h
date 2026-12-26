// What the menus need for the upscalers (upscale_menu.cpp): the rows "upscaling" and "upscaling_quality" of the table (launcher/src/options.cpp), and the pages behind "UPSCALING DOWNLOADS". The pages are drawn by menu_book.cpp like every other (struct More)
#pragma once
#include "menu_book.h"
namespace tmx::rt::menus {
void upscale_rows();                                                   // once at the start: gives pc_settings.h the reasons for grey rows (upscaling_quality, supersampling, antialiasing) and the texts of the choices
void upscale_into(Outside& o);                                         // behind extras_into(): adds the line under "Upscaling quality", its pages, and what really runs to the hints of the two rows
}
