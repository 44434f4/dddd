#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "src/Core/Application.h"
#include "src/Graphics/Renderer.h"

int main() {
	if (!Application::initialize(800, 600))
	{
		return 1;
	}

	Application::Run();
	Application::Shutdown();

	return 0;
}
