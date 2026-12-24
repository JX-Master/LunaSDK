/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file main.cpp
* @author JXMaster
* @date 2022/8/2
*/
#include "../RHITestBed/RHITestBed.hpp"
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Math/Color.hpp>
#include <Luna/Runtime/Log.hpp>
#include <Luna/Runtime/Thread.hpp>
#include <Luna/Window/Event.hpp>
#include <Luna/Window/AppMain.hpp>

using namespace Luna;
using namespace Luna::RHI;
using namespace Luna::RHITestBed;

RV start()
{

    return ok;
}

void draw()
{
    auto cb = get_command_buffer();
    cb->resource_barrier({},
        {
            {get_back_buffer(), TEXTURE_BARRIER_ALL_SUBRESOURCES, TextureStateFlag::automatic, TextureStateFlag::color_attachment_write, ResourceBarrierFlag::discard_content}
        });
    RenderPassDesc render_pass;
    render_pass.color_attachments[0] = ColorAttachment(get_back_buffer(), LoadOp::clear, StoreOp::store, Color::blue_violet());
    cb->begin_render_pass(render_pass);
    cb->end_render_pass();
}

void resize(u32 width, u32 height)
{
}

void cleanup()
{
}

int luna_main(int argc, const char* argv[])
{
    if(Luna::failed(Luna::init())) return -1;
    lutry
    {
        luexp(add_modules({module_rhi_test_bed()}));
        luexp(init_modules());
        register_init_func(start);
        register_close_func(cleanup);
        register_resize_func(resize);
        register_draw_func(draw);
        luexp(RHITestBed::init());
        while(true)
        {
            lupanic_if_failed(Window::process_events(0));
            auto window = RHITestBed::get_window();
            if(window->is_closed()) break;
            if(window->is_minimized())
            {
                sleep(100);
                continue;
            }
            luexp(RHITestBed::update());
        }
        RHITestBed::close();
    }
    lucatch
    {
        log_error("RHITest", "%s", explain(luerr));
        Luna::close();
        return -1;
    }
    Luna::close();
    return 0;
}
