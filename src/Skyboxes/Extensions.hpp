#pragma once

#include <boost/di.hpp>
#include <fruit/fruit.h>

#include "./Pipelines/SkyboxPipeline.hpp"
#include "../Devices/Extensions.hpp"
#include "../Engine/Extensions.hpp"

namespace drk::Skyboxes {
	fruit::Component<std::function<std::unique_ptr<Pipelines::SkyboxPipeline>()>> addSkyboxes() {
		return fruit::createComponent()
			.registerFactory<std::unique_ptr<Pipelines::SkyboxPipeline>(const Devices::DeviceContext &deviceContext,
				Engine::EngineState &engineState,
				const Engine::DescriptorSetLayouts &descriptorSetLayouts)>(
				[](const Devices::DeviceContext &deviceContext,
					Engine::EngineState &engineState,
					const Engine::DescriptorSetLayouts &descriptorSetLayouts) {
					return std::make_unique<Pipelines::SkyboxPipeline>(deviceContext, engineState, descriptorSetLayouts);
				})
			.install(Engine::addEngine)
			.install(Devices::addDevices);
	}
	auto AddSkyboxes() {
		return boost::di::make_injector(boost::di::bind<Pipelines::SkyboxPipeline>.to<Pipelines::SkyboxPipeline>());
	}
}  // namespace drk::Skyboxes
