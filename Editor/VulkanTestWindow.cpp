#include "VulkanTestWindow.h"
#include "VulkanTestShaders.inl"
#include "Graphics/VulkanDevice.h"
#include "Platform/Window.h"
#include "Platform/Platform.h"
#include "Project/ProjectSettings.h"
#include "Core/Log.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

namespace BE {
using namespace Vk;

namespace {
struct PushData { float time; float aspect; int mode; };   // matches Tools/Shaders/VulkanTest.*

struct TestPipeline {
    VkDevice device = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;

    bool Create(VulkanDevice& vk)
    {
        device = vk.Device();
        VkShaderModule vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE;
        VkShaderModuleCreateInfo mi { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
        mi.codeSize = sizeof(kVulkanTestVert);
        mi.pCode = kVulkanTestVert;
        if (vkCreateShaderModule(device, &mi, nullptr, &vert) != VK_SUCCESS) return false;
        mi.codeSize = sizeof(kVulkanTestFrag);
        mi.pCode = kVulkanTestFrag;
        if (vkCreateShaderModule(device, &mi, nullptr, &frag) != VK_SUCCESS) { vkDestroyShaderModule(device, vert, nullptr); return false; }

        VkPushConstantRange push { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushData) };
        VkPipelineLayoutCreateInfo li { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        li.pushConstantRangeCount = 1;
        li.pPushConstantRanges = &push;
        bool ok = vkCreatePipelineLayout(device, &li, nullptr, &layout) == VK_SUCCESS;

        VkPipelineShaderStageCreateInfo stages[2] = {};
        stages[0] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;   stages[0].module = vert; stages[0].pName = "main";
        stages[1] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = frag; stages[1].pName = "main";

        VkPipelineVertexInputStateCreateInfo vin { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };   // positions come from gl_VertexIndex
        VkPipelineInputAssemblyStateCreateInfo ia { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
        vp.viewportCount = 1;
        vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState blend {};
        blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        cb.attachmentCount = 1;
        cb.pAttachments = &blend;
        VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };   // resizing needs no new pipeline
        VkPipelineDynamicStateCreateInfo ds { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
        ds.dynamicStateCount = 2;
        ds.pDynamicStates = dyn;

        VkGraphicsPipelineCreateInfo pi { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pi.stageCount = 2;
        pi.pStages = stages;
        pi.pVertexInputState = &vin;
        pi.pInputAssemblyState = &ia;
        pi.pViewportState = &vp;
        pi.pRasterizationState = &rs;
        pi.pMultisampleState = &ms;
        pi.pColorBlendState = &cb;
        pi.pDynamicState = &ds;
        pi.layout = layout;
        pi.renderPass = vk.ScreenRenderPass();
        pi.subpass = 0;
        ok = ok && vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pi, nullptr, &pipeline) == VK_SUCCESS;
        vkDestroyShaderModule(device, vert, nullptr);    // the pipeline keeps its own copy
        vkDestroyShaderModule(device, frag, nullptr);
        return ok;
    }

    void Destroy()
    {
        if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
        if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
        pipeline = VK_NULL_HANDLE;
        layout = VK_NULL_HANDLE;
    }
};
} // namespace

int RunVulkanTestWindow(int argc, char** argv)
{
    long maxFrames = 0;
    bool vsync = true;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) maxFrames = std::atol(argv[++i]);
        else if (std::strcmp(argv[i], "--no-vsync") == 0) vsync = false;
    }

    ProjectSettings settings;          // defaults: GPU messages on (= validation layer, if installed)
    settings.vsync = vsync;
    settings.productName = "Brick Engine Vulkan Test";

    VulkanDevice vk;
    Window window;
    if (!window.Create("Brick Engine - Vulkan Test", 960, 600, settings, vk)) {
        Log::Error("Vulkan Test: no Vulkan window (%s)", vk.LastError().c_str());
        return 2;
    }
    if (!vk.Init(window.Handle(), settings)) {
        Log::Error("Vulkan Test: Vulkan didn't start (%s)", vk.LastError().c_str());
        vk.Shutdown();
        window.Destroy();
        return 3;
    }
    GraphicsDevice::SetActive(&vk);
    TestPipeline test;
    if (!test.Create(vk)) {
        Log::Error("Vulkan Test: the test shaders didn't load on this GPU");
        test.Destroy();
        vk.Shutdown();
        window.Destroy();
        return 4;
    }

    const GraphicsDeviceInfo& info = vk.Info();
    glfwSetKeyCallback(window.Handle(), [](GLFWwindow* w, int key, int, int action, int) {
        if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) glfwSetWindowShouldClose(w, GLFW_TRUE);
    });

    double start = glfwGetTime(), lastTitle = start;
    long frames = 0, framesSinceTitle = 0;
    while (!window.ShouldClose()) {
        window.PollEvents();
        double now = glfwGetTime();
        if (now - lastTitle >= 0.5) {
            char title[512];
            std::snprintf(title, sizeof(title), "Brick Engine - Vulkan Test  |  %s (%s)  |  %s  |  %.0f fps  |  validation: %s",
                          info.deviceName.c_str(), info.deviceType.c_str(), info.api.c_str(),
                          framesSinceTitle / (now - lastTitle),
                          vk.ValidationOn() ? (std::to_string(vk.ValidationMessages()) + " messages").c_str() : "not installed");
            window.SetTitle(title);
            lastTitle = now;
            framesSinceTitle = 0;
        }
        if (!vk.BeginFrame()) {                 // minimized or resizing: try again shortly
            glfwWaitEventsTimeout(0.05);
            continue;
        }
        VkCommandBuffer cmd = vk.CommandBuffer();
        VkExtent2D size = vk.ScreenSize();
        PushData push { (float)(now - start), (float)size.width / (float)size.height, 0 };
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, test.pipeline);
        vkCmdPushConstants(cmd, test.layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(cmd, 3, 1, 0, 0);             // background
        push.mode = 1;
        vkCmdPushConstants(cmd, test.layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(cmd, 3, 1, 0, 0);             // spinning triangle
        vk.EndFrame();
        ++frames;
        ++framesSinceTitle;
        if (maxFrames > 0 && frames >= maxFrames) break;
    }

    double seconds = glfwGetTime() - start;
    int messages = vk.ValidationMessages();
    Log::Info("Vulkan Test: %ld frames in %.1f s (%.0f fps) on %s, %s; validation %s",
              frames, seconds, seconds > 0 ? frames / seconds : 0.0, info.deviceName.c_str(), info.api.c_str(),
              vk.ValidationOn() ? (std::to_string(messages) + " messages").c_str() : "not installed");
    vkDeviceWaitIdle(vk.Device());
    test.Destroy();
    GraphicsDevice::SetActive(nullptr);
    vk.Shutdown();
    window.Destroy();
    return messages == 0 ? 0 : 5;
}

bool LaunchVulkanTestWindow()
{
    std::string exe = Platform::ExecutablePath();
    if (exe.empty() || !Platform::LaunchProcess(exe, { "--vulkan-test" }, true)) {
        Log::Error("Couldn't start the Vulkan Test Window");
        return false;
    }
    Log::Info("Started the Vulkan Test Window (a separate program - closing it doesn't affect the editor)");
    return true;
}

} // namespace BE
