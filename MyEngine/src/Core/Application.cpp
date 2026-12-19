
#include "Application.h"
#include "../Graphics/Renderer.h"
#include "../Graphics/Renderer2D.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include "EditorLayer.h"
#include <iostream>

GLFWwindow* Application::window = nullptr;


bool Application::initialize(int width, int height)
{
    if (!glfwInit())
    {
        std::cout << "Failed to initialize GLFW\n";
        return false;
    }

    window = glfwCreateWindow(
        width, height,
        "My 2D Engine",
        nullptr, nullptr
    );

    if (window == nullptr)
    {
        std::cout << "Failed to create GLFW window\n";
        glfwTerminate();
        return false;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cout << "Failed to initialize GLAD\n";
        glfwDestroyWindow(window);
        window = nullptr;
        glfwTerminate();
        return false;
    }

    // Инициализация ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    // Инициализация Renderer
    
    Renderer::InitShader();
    Renderer::InitGeom();

    Renderer2D::Init();
    EditorLayer::Init();

    return true;
}






void Application::Run()
{
    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();

        // Получаем актуальный размер framebuffer каждый кадр
        int framebufferWidth = 0;
        int framebufferHeight = 0;

        glfwGetFramebufferSize(
            window,
            &framebufferWidth,
            &framebufferHeight
        );

        // Обновляем область вывода OpenGL
        glViewport(
            0,
            0,
            framebufferWidth,
            framebufferHeight
        );

        // Начинаем новый кадр ImGui
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // Строим интерфейс редактора
        EditorLayer::Render();

        // Очищаем основной экран (сцена рисуется в FBO окна Scene View)
        glClearColor(0.10f, 0.10f, 0.15f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        // Рисуем интерфейс поверх
        ImGui::Render();

        ImGui_ImplOpenGL3_RenderDrawData(
            ImGui::GetDrawData()
        );

        glfwSwapBuffers(window);
    }
}

void Application::Shutdown()
{
    if (window == nullptr)
    {
        return;
    }

    // Освобождаем сцену и компоненты, пока GL-контекст ещё жив.
    EditorLayer::Shutdown();
    Renderer2D::Shutdown();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    window = nullptr;

    glfwTerminate();
}




