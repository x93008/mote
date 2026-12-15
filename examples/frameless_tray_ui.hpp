#pragma once

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
namespace frameless_tray {
inline void paint(HDC dc, int width, int height) {
  RECT r{0, 0, width, height};
  HBRUSH bg = CreateSolidBrush(RGB(18, 25, 31)); FillRect(dc, &r, bg); DeleteObject(bg);
  HPEN pen = CreatePen(PS_SOLID, 1, RGB(55, 75, 77));
  auto old = SelectObject(dc, pen); MoveToEx(dc, 36, 34, nullptr); LineTo(dc, width-36, 34);
  SelectObject(dc, old); DeleteObject(pen);
  SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(116, 210, 176));
  HFONT label = CreateFontW(13,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  old = SelectObject(dc,label); RECT a{38,53,width-38,80}; DrawTextW(dc,L"M O T E   /   DESKTOP COMPANION",-1,&a,DT_LEFT|DT_SINGLELINE|DT_VCENTER);
  SelectObject(dc,old); DeleteObject(label); SetTextColor(dc,RGB(237,242,236));
  HFONT title=CreateFontW(34,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Georgia");
  old=SelectObject(dc,title); RECT b{36,105,width-36,157}; DrawTextW(dc,L"A quieter kind of window",-1,&b,DT_LEFT|DT_SINGLELINE|DT_VCENTER);
  SelectObject(dc,old); DeleteObject(title); SetTextColor(dc,RGB(167,184,180));
  RECT c{38,174,width-38,205}; DrawTextW(dc,L"This whole surface moves with you.",-1,&c,DT_LEFT|DT_SINGLELINE|DT_VCENTER);
  RECT d{38,204,width-38,235}; DrawTextW(dc,L"Open the tray menu to show, hide, or quit.",-1,&d,DT_LEFT|DT_SINGLELINE|DT_VCENTER);
  SetTextColor(dc,RGB(116,210,176)); RECT e{38,height-54,width-38,height-28};
  DrawTextW(dc,L"●  READY   ·   ESC TO QUIT",-1,&e,DT_LEFT|DT_SINGLELINE|DT_VCENTER);
}
}
#elif defined(__APPLE__)
#import <Cocoa/Cocoa.h>
namespace frameless_tray {
inline void paint(CGContextRef c, CGRect r) {
  CGContextSetFillColorWithColor(c, [NSColor colorWithCalibratedRed:.071 green:.098 blue:.122 alpha:1].CGColor); CGContextFillRect(c,r);
  NSDictionary* small=@{NSFontAttributeName:[NSFont systemFontOfSize:11 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:[NSColor colorWithCalibratedRed:.45 green:.82 blue:.69 alpha:1]};
  NSFont* displayFont=[NSFont fontWithName:@"Georgia" size:31];
  if (displayFont == nil) displayFont=[NSFont systemFontOfSize:31];
  NSDictionary* head=@{NSFontAttributeName:displayFont,NSForegroundColorAttributeName:[NSColor colorWithCalibratedWhite:.94 alpha:1]};
  NSDictionary* body=@{NSFontAttributeName:[NSFont systemFontOfSize:14],NSForegroundColorAttributeName:[NSColor colorWithCalibratedWhite:.68 alpha:1]};
  [@"M O T E   /   DESKTOP COMPANION" drawAtPoint:NSMakePoint(38,r.size.height-75) withAttributes:small];
  [@"A quieter kind of window" drawAtPoint:NSMakePoint(36,r.size.height-142) withAttributes:head];
  [@"This whole surface moves with you." drawAtPoint:NSMakePoint(38,r.size.height-183) withAttributes:body];
  [@"Open the menu bar icon to show, hide, or quit." drawAtPoint:NSMakePoint(38,r.size.height-207) withAttributes:body];
  [@"●  READY   ·   ESC TO QUIT" drawAtPoint:NSMakePoint(38,28) withAttributes:small];
  CGContextSetStrokeColorWithColor(c,[NSColor colorWithCalibratedWhite:.22 alpha:1].CGColor); CGContextMoveToPoint(c,36,r.size.height-35); CGContextAddLineToPoint(c,r.size.width-36,r.size.height-35); CGContextStrokePath(c);
}
}
#elif defined(__linux__)
#include <cairo.h>
namespace frameless_tray {
inline void paint(cairo_t* c, int width, int height) {
  cairo_set_source_rgb(c,.071,.098,.122); cairo_paint(c);
  cairo_set_source_rgb(c,.45,.82,.69); cairo_select_font_face(c,"Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_BOLD); cairo_set_font_size(c,11); cairo_move_to(c,38,70); cairo_show_text(c,"M O T E   /   DESKTOP COMPANION");
  cairo_set_source_rgb(c,.94,.95,.93); cairo_select_font_face(c,"Serif",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL); cairo_set_font_size(c,31); cairo_move_to(c,36,140); cairo_show_text(c,"A quieter kind of window");
  cairo_set_source_rgb(c,.67,.72,.70); cairo_select_font_face(c,"Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL); cairo_set_font_size(c,14); cairo_move_to(c,38,181); cairo_show_text(c,"This whole surface moves with you."); cairo_move_to(c,38,205); cairo_show_text(c,"Open the tray menu to show, hide, or quit.");
  cairo_set_source_rgb(c,.45,.82,.69); cairo_set_font_size(c,11); cairo_move_to(c,38,height-28); cairo_show_text(c,"●  READY   ·   ESC TO QUIT");
  cairo_set_source_rgb(c,.22,.29,.30); cairo_move_to(c,36,35); cairo_line_to(c,width-36,35); cairo_stroke(c);
}
}
#endif
