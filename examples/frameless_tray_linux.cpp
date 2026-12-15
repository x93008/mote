#include "frameless_tray_ui.hpp"
#include <mote/window.hpp>
#include <gtk/gtk.h>
#include <exception>
#include <iostream>
#include <utility>
#include <algorithm>
#include <cmath>

namespace frameless_tray {
namespace {
GtkWidget* host; GtkStatusIcon* icon; mote::Window* window; mote::Application* app;
GtkWidget* popup_menu;
bool warned_unembedded;
guint embedding_source, smoke_source;
gulong draw_signal, key_signal, popup_signal, activate_signal, clip_signal, map_signal;
bool rounded_clip;
void update_clip(GtkWidget* widget) noexcept {
  if (!gtk_widget_get_realized(widget)) return;
  const int width=gtk_widget_get_allocated_width(widget),height=gtk_widget_get_allocated_height(widget);
  if(width<=0||height<=0)return;
  cairo_region_t* region=cairo_region_create();
  for(int y=0;y<height;++y){const double dy=std::max(0.0,16.0-std::min(y+0.5,height-y-0.5));const int inset=dy>=16.0?16:static_cast<int>(std::ceil(16.0-std::sqrt(256.0-dy*dy)));cairo_rectangle_int_t row{inset,y,std::max(0,width-2*inset),1};if(row.width>0)cairo_region_union_rectangle(region,&row);}
  gtk_widget_shape_combine_region(widget,region);
  gtk_widget_input_shape_combine_region(widget,region);
  rounded_clip=gtk_widget_get_window(widget)!=nullptr;
  cairo_region_destroy(region);
}
void size_allocate(GtkWidget* widget,GtkAllocation*,gpointer) noexcept {update_clip(widget);}
void mapped(GtkWidget* widget,gpointer) noexcept {update_clip(widget);}
void action(GtkMenuItem* item, gpointer) noexcept {
  try {
    const auto id = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(item), "action"));
    if (id == 1) window->show(); else if (id == 2) window->hide(); else app->quit();
  } catch (...) { std::terminate(); }
}
void popup(GtkStatusIcon*, guint button, guint time, gpointer) noexcept {
  try {
    if (popup_menu) gtk_widget_destroy(popup_menu);
    GtkWidget* menu=gtk_menu_new(); popup_menu=menu;
    const char* labels[]={"Show","Hide","Quit"};
    for(int i=0;i<3;++i){ auto* item=gtk_menu_item_new_with_label(labels[i]); g_object_set_data(G_OBJECT(item),"action",GINT_TO_POINTER(i+1)); g_signal_connect(item,"activate",G_CALLBACK(action),nullptr); gtk_menu_shell_append(GTK_MENU_SHELL(menu),item); }
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    gtk_widget_show_all(menu); gtk_menu_popup(GTK_MENU(menu),nullptr,nullptr,gtk_status_icon_position_menu,icon,button,time);
#pragma GCC diagnostic pop
  } catch (...) { std::terminate(); }
}
void activate(GtkStatusIcon*, gpointer) noexcept { try { if (gtk_widget_get_visible(GTK_WIDGET(gtk_widget_get_toplevel(host)))) window->hide(); else window->show(); } catch (...) { std::terminate(); } }
gboolean draw(GtkWidget*, cairo_t* cr, gpointer) noexcept { try { GtkAllocation a{}; gtk_widget_get_allocation(host,&a); paint(cr,a.width,a.height); } catch (...) { std::terminate(); } return FALSE; }
gboolean key(GtkWidget*, GdkEventKey* e, gpointer) noexcept { if(e->keyval==GDK_KEY_Escape){try{app->quit();}catch(...){std::terminate();}return TRUE;}return FALSE; }
gboolean check_embedding(gpointer) noexcept {
  embedding_source=0;
  if (!icon || warned_unembedded) return G_SOURCE_REMOVE;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
  const gboolean is_embedded=gtk_status_icon_is_embedded(icon);
#pragma GCC diagnostic pop
  if (!is_embedded) {
    std::cerr << "Mote tray example: no legacy XEmbed system tray is available. "
                 "Xvfb and some GNOME sessions have no tray; Escape quits.\n";
    warned_unembedded=true;
  }
  return G_SOURCE_REMOVE;
}
}
bool install(mote::NativeHandle handle,mote::Window& w,mote::Application& a) {
  host=GTK_WIDGET(std::get<mote::GtkHandle>(handle).container); window=&w; app=&a;
  GtkWidget* top=gtk_widget_get_toplevel(host);clip_signal=g_signal_connect(top,"size-allocate",G_CALLBACK(size_allocate),nullptr);map_signal=g_signal_connect(top,"map",G_CALLBACK(mapped),nullptr);if(gtk_widget_get_realized(top))update_clip(top);
  gtk_widget_add_events(host,GDK_KEY_PRESS_MASK); draw_signal=g_signal_connect(host,"draw",G_CALLBACK(draw),nullptr); key_signal=g_signal_connect(host,"key-press-event",G_CALLBACK(key),nullptr); gtk_widget_set_can_focus(host,TRUE);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
  icon=gtk_status_icon_new_from_icon_name("applications-graphics");
  if(!icon){ return false; }
  gtk_status_icon_set_tooltip_text(icon,"Mote — Quietly here"); popup_signal=g_signal_connect(icon,"popup-menu",G_CALLBACK(popup),nullptr); activate_signal=g_signal_connect(icon,"activate",G_CALLBACK(activate),nullptr);
#pragma GCC diagnostic pop
  embedding_source=g_timeout_add(1500,check_embedding,nullptr);
  return true;
}
bool available(){
  if (!icon) return false;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
  const bool is_embedded=gtk_status_icon_is_embedded(icon)!=FALSE;
#pragma GCC diagnostic pop
  return is_embedded;
}
gboolean smoke_done(gpointer data) noexcept { smoke_source=0;auto* pair=static_cast<std::pair<mote::Window*,mote::Application*>*>(data);try{const bool valid=rounded_clip;pair->first->hide();pair->first->show();pair->second->quit(valid?0:1);}catch(...){std::terminate();}return G_SOURCE_REMOVE; }
void schedule_smoke(mote::Window& w,mote::Application& a){auto* pair=new std::pair<mote::Window*,mote::Application*>{&w,&a};smoke_source=g_timeout_add_full(G_PRIORITY_DEFAULT,120,smoke_done,pair,[](gpointer data){delete static_cast<std::pair<mote::Window*,mote::Application*>*>(data);});}
void uninstall(){if(embedding_source)g_source_remove(embedding_source);if(smoke_source)g_source_remove(smoke_source);embedding_source=smoke_source=0;if(host){if(draw_signal)g_signal_handler_disconnect(host,draw_signal);if(key_signal)g_signal_handler_disconnect(host,key_signal);GtkWidget* top=gtk_widget_get_toplevel(host);if(clip_signal)g_signal_handler_disconnect(top,clip_signal);if(map_signal)g_signal_handler_disconnect(top,map_signal);gtk_widget_shape_combine_region(top,nullptr);gtk_widget_input_shape_combine_region(top,nullptr);}draw_signal=key_signal=clip_signal=map_signal=0;rounded_clip=false;if(popup_menu){gtk_widget_destroy(popup_menu);popup_menu=nullptr;}if(icon){if(popup_signal)g_signal_handler_disconnect(icon,popup_signal);if(activate_signal)g_signal_handler_disconnect(icon,activate_signal);g_object_unref(icon);icon=nullptr;}popup_signal=activate_signal=0;host=nullptr;window=nullptr;app=nullptr;warned_unembedded=false;}
}
