// deferred rendering and then forward transparency pass

#include "VulkanDynamicRenderingBase.hpp"
#include "VulkanglTFModel.h"

class VulkanExample : public VulkanExampleBaseDynamicRendering
{
public:
	// G-Buffer framebuffer attachments
	struct FramebufferAttachment
	{
		VkImage image{ VK_NULL_HANDLE };
		VkDeviceMemory memory{ VK_NULL_HANDLE };
		VkImageView view{ VK_NULL_HANDLE };
		VkFormat format;
		VkSampler sampler;
	};

	struct Attachments
	{
		FramebufferAttachment position, normal, albedo;
		int32_t width;
		int32_t height;
	} attachments;

public:
	VulkanExample() : VulkanExampleBaseDynamicRendering()
	{
		title = "Subpasses";
		camera.type = Camera::CameraType::firstperson;
		camera.movementSpeed = 5.0f;
		camera.setPosition(glm::vec3(-3.2f, 1.0f, 5.9f));
		camera.setRotation(glm::vec3(0.5f, 210.05f, 0.0f));
		camera.setPerspective(60.0f, (float)width / (float)height, 0.1f, 256.0f);
		ui.subpass = 2;

		enabledFeatures.fragmentStoresAndAtomics = VK_TRUE;
	}

	~VulkanExample()
	{
		if(device)
		{
			vkDestroyPipeline(device, pipelines.offscreen, nullptr);
			vkDestroyPipeline(device, pipelines.composition, nullptr);
			vkDestroyPipeline(device, pipelines.transparent, nullptr);

			vkDestroyPipelineLayout(device, pipelineLayouts.offscreen, nullptr);
			vkDestroyPipelineLayout(device, pipelineLayouts.composition, nullptr);
			vkDestroyPipelineLayout(device, pipelineLayouts.transparent, nullptr);

			vkDestroyDescriptorSetLayout(device, descriptorSetLayouts.scene, nullptr);
			vkDestroyDescriptorSetLayout(device, descriptorSetLayouts.composition, nullptr);
			vkDestroyDescriptorSetLayout(device, descriptorSetLayouts.transparent, nullptr);

			clearAttachment(&attachments.position);
			clearAttachment(&attachments.normal);
			clearAttachment(&attachments.albedo);

			textures.glass.destroy();

			vkDestroyCommandPool(device, commandPool, nullptr);


			for (size_t i = 0; i < presentCompleteSemaphores.size(); i++)
			{
				vkDestroySemaphore(device, presentCompleteSemaphores[i], nullptr);
			}

			for (size_t i = 0; i < renderCompleteSemaphores.size(); i++)
			{
				vkDestroySemaphore(device, renderCompleteSemaphores[i], nullptr);
			}

			for (uint32_t i = 0; i < MAX_CONCURRENT_FRAMES; i++)
			{
				vkDestroyFence(device, waitFences[i], nullptr);

				vkDestroyBuffer(device, uniformBuffers[i].GBuffer.handle, nullptr);
				vkFreeMemory(device, uniformBuffers[i].GBuffer.memory, nullptr);

				vkDestroyBuffer(device, uniformBuffers[i].lights.handle, nullptr);
				vkFreeMemory(device, uniformBuffers[i].lights.memory, nullptr);
			}
		}
	}

	virtual void getEnabledFeatures()
	{
		if(deviceFeatures.samplerAnisotropy)
		{
			enabledFeatures.samplerAnisotropy = VK_TRUE;
		}
		
		if(deviceFeatures.independentBlend)
		{
			enabledFeatures.independentBlend = VK_TRUE;
		}
	}

	void clearAttachment(FramebufferAttachment* attachment)
	{
		if(attachment->sampler != VK_NULL_HANDLE)
		{
			vkDestroySampler(device, attachment->sampler, nullptr);
		}

		if(attachment->view != VK_NULL_HANDLE)
		{
			vkDestroyImageView(device, attachment->view, nullptr);
		}

		if(attachment->image != VK_NULL_HANDLE)
		{
			vkDestroyImage(device, attachment->image, nullptr);
		}

		if(attachment->memory != VK_NULL_HANDLE)
		{
			vkFreeMemory(device, attachment->memory, nullptr);
		}
	}

	void createAttachmemt(VkFormat format, VkImageUsageFlags usage, FramebufferAttachment* attachment)
	{
		if(attachment->image != VK_NULL_HANDLE)
		{
			clearAttachment(attachment);
		}

		VkImageAspectFlags aspectMask = 0;

		attachment->format = format;

		if(usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
		{
			aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		}

		if(usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)
		{
			aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
		}

		assert(aspectMask > 0);

		VkImageCreateInfo image = vkt::initializers::imageCreateInfo();
		image.pNext = nullptr;
		image.flags = 0;
		image.imageType = VK_IMAGE_TYPE_2D;
		image.format = format;
		image.extent.width = attachments.width;
		image.extent.height = attachments.height;
		image.extent.depth = 1;
		image.mipLevels = 1;
		image.arrayLayers = 1;
		image.samples = VK_SAMPLE_COUNT_1_BIT;
		image.tiling = VK_IMAGE_TILING_OPTIMAL;
		image.usage = usage | VK_IMAGE_USAGE_SAMPLED_BIT;
		image.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		image.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		VK_CHECK_RESULT(vkCreateImage(device, &image, nullptr, &attachment->image));
		
		VkMemoryAllocateInfo memoryAllocInfo = vkt::initializers::memoryAllocateInfo();
		VkMemoryRequirements memoryReqs;

		vkGetImageMemoryRequirements(device, attachment->image, &memoryReqs);
		memoryAllocInfo.allocationSize = memoryReqs.size;
		memoryAllocInfo.memoryTypeIndex = getMemoryTypeIndex(memoryReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		VK_CHECK_RESULT(vkAllocateMemory(device, &memoryAllocInfo, nullptr, &attachment->memory));
		VK_CHECK_RESULT(vkBindImageMemory(device, attachment->image, attachment->memory, 0));

		VkSamplerCreateInfo samplerCreateInfo = vkt::initializers::samplerCreateInfo();
		samplerCreateInfo.magFilter = VK_FILTER_NEAREST;
		samplerCreateInfo.minFilter = VK_FILTER_NEAREST;
		samplerCreateInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		samplerCreateInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerCreateInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerCreateInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerCreateInfo.maxAnisotropy = 1.0f;
		samplerCreateInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
		VK_CHECK_RESULT(vkCreateSampler(device, &samplerCreateInfo, nullptr, &attachment->sampler));


		VkImageViewCreateInfo imageView = vkt::initializers::imageViewCreateInfo();
		imageView.viewType = VK_IMAGE_VIEW_TYPE_2D;
		imageView.format = format;
		imageView.subresourceRange = {};
		imageView.subresourceRange.aspectMask = aspectMask;
		imageView.subresourceRange.baseMipLevel = 0;
		imageView.subresourceRange.levelCount = 1;
		imageView.subresourceRange.baseArrayLayer = 0;
		imageView.subresourceRange.layerCount = 1;
		imageView.image = attachment->image;
		VK_CHECK_RESULT(vkCreateImageView(device, &imageView, nullptr, &attachment->view));
	}

	// color attachments for g buffer component
	void createGBufferAttachments()
	{
		createAttachmemt(VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, &attachments.position); // world space position;
		createAttachmemt(VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, &attachments.normal); // world space normal;
		createAttachmemt(VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, &attachments.albedo); // albedo;
	}

	void setupFramebuffer()
	{
		if(attachments.width != this->width || attachments.height != this->height)
		{
			attachments.width = this->width;
			attachments.height = this->height;

			createGBufferAttachments();
			if(descriptorSets[0].composition != VK_NULL_HANDLE )
			{
				VkDescriptorImageInfo textureDescriptorPosition = vkt::initializers::descriptorImageInfo(attachments.position.sampler, attachments.position.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
				VkDescriptorImageInfo textureDescriptorNormal = vkt::initializers::descriptorImageInfo(attachments.normal.sampler, attachments.normal.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
				VkDescriptorImageInfo textureDescriptorAlbedo = vkt::initializers::descriptorImageInfo(attachments.albedo.sampler, attachments.albedo.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

				for(size_t i = 0; i < uniformBuffers.size(); i++)
				{
					std::vector<VkWriteDescriptorSet> writeDescriptorSets
					{
						// transparent/forward pipeline
						vkt::initializers::writeDescriptorSet(descriptorSets[i].transparent, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , 1, &textureDescriptorPosition),

						// composition pass
						vkt::initializers::writeDescriptorSet(descriptorSets[i].composition, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , 0, &textureDescriptorPosition),
						vkt::initializers::writeDescriptorSet(descriptorSets[i].composition, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , 1, &textureDescriptorNormal),
						vkt::initializers::writeDescriptorSet(descriptorSets[i].composition, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , 2, &textureDescriptorAlbedo),
					};
					vkUpdateDescriptorSets(device, static_cast<uint32_t>(writeDescriptorSets.size()), writeDescriptorSets.data(), 0, nullptr);
				}
			}
		}
	}

	void loadAssets()
	{
		const uint32_t glTFLoadingFlags = vkglTF::FileLoadingFlags::PreTransformVertices | vkglTF::FileLoadingFlags::PreMultiplyVertexColors | vkglTF::FileLoadingFlags::FlipY;
		models.scene.loadFromFile(getAssetPath() + "models/samplebuilding.gltf", vulkanDevice, queue, glTFLoadingFlags);
		models.transparent.loadFromFile(getAssetPath() + "models/samplebuilding_glass.gltf", vulkanDevice, queue, glTFLoadingFlags);
		textures.glass.loadFromFile(getAssetPath() + "textures/colored_glass_rgba.ktx", VK_FORMAT_R8G8B8A8_UNORM, vulkanDevice, queue);
	}


	void setupDescriptors()
	{
		std::vector<VkDescriptorPoolSize> poolSizes
		{
			vkt::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, MAX_CONCURRENT_FRAMES * 2),
			vkt::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, MAX_CONCURRENT_FRAMES),
			vkt::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , MAX_CONCURRENT_FRAMES * 5)
		};
		VkDescriptorPoolCreateInfo descriptorPoolCreateInfo = vkt::initializers::descriptorPoolCreateInfo(static_cast<uint32_t>(poolSizes.size()), poolSizes.data(), maxConcurrentFrames * 5);
		VK_CHECK_RESULT(vkCreateDescriptorPool(device, &descriptorPoolCreateInfo, nullptr, &descriptorPool));

		// layouts
		// offscreen scene rendering
		std::vector<VkDescriptorSetLayoutBinding> descriptorSetLayoutBindings
		{
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT, 0)
		};
		VkDescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo = vkt::initializers::descriptorSetLayoutCreateInfo(descriptorSetLayoutBindings);
		VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &descriptorSetLayoutCreateInfo, nullptr, &descriptorSetLayouts.scene));

		// composition pass
		descriptorSetLayoutBindings =
		{
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , VK_SHADER_STAGE_FRAGMENT_BIT, 0),
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , VK_SHADER_STAGE_FRAGMENT_BIT, 1),
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , VK_SHADER_STAGE_FRAGMENT_BIT, 2),
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_FRAGMENT_BIT, 3)
		};
		descriptorSetLayoutCreateInfo = vkt::initializers::descriptorSetLayoutCreateInfo(descriptorSetLayoutBindings);
		VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &descriptorSetLayoutCreateInfo, nullptr, &descriptorSetLayouts.composition));

		// transparent forward pipeline
		descriptorSetLayoutBindings =
		{
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT, 0),
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER ,VK_SHADER_STAGE_FRAGMENT_BIT, 1),
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 2)
		};
		descriptorSetLayoutCreateInfo = vkt::initializers::descriptorSetLayoutCreateInfo(descriptorSetLayoutBindings);
		VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &descriptorSetLayoutCreateInfo, nullptr, &descriptorSetLayouts.transparent));

		VkDescriptorImageInfo textureDescriptorPosition = vkt::initializers::descriptorImageInfo(attachments.position.sampler, attachments.position.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
		VkDescriptorImageInfo textureDescriptorNormal = vkt::initializers::descriptorImageInfo(attachments.normal.sampler, attachments.normal.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
		VkDescriptorImageInfo textureDescriptorAlbedo = vkt::initializers::descriptorImageInfo(attachments.albedo.sampler, attachments.albedo.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

		// descriptor sets per frame -  just like buffers
		// images and static buffers do not need to be duplicated per frame - we reuse the same for each frame
		for(auto i = 0; i < uniformBuffers.size(); i++)
		{
			// scene - offscreen
			VkDescriptorSetAllocateInfo descriptorSetAllocInfo = vkt::initializers::descriptorSetAllocateInfo(descriptorPool, &descriptorSetLayouts.scene, 1);
			VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &descriptorSetAllocInfo, &descriptorSets[i].scene));

			VkDescriptorBufferInfo descriptorBufferInfo
			{
				.buffer = uniformBuffers[i].GBuffer.handle,
				.range = sizeof(UBOGBuffer)
			};

			std::vector<VkWriteDescriptorSet> writeDescriptorSets
			{
				//  binding 0 - vertex shader uniform buffer
				vkt::initializers::writeDescriptorSet(descriptorSets[i].scene, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &descriptorBufferInfo)
			};
			vkUpdateDescriptorSets(device, static_cast<uint32_t>(writeDescriptorSets.size()), writeDescriptorSets.data(), 0, nullptr);

			// Transparent forward pipeline
			descriptorSetAllocInfo = vkt::initializers::descriptorSetAllocateInfo(descriptorPool, &descriptorSetLayouts.transparent, 1);
			VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &descriptorSetAllocInfo, &descriptorSets[i].transparent));

			writeDescriptorSets =
			{
				vkt::initializers::writeDescriptorSet(descriptorSets[i].transparent, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &descriptorBufferInfo), 
				vkt::initializers::writeDescriptorSet(descriptorSets[i].transparent, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , 1, &textureDescriptorPosition),
				vkt::initializers::writeDescriptorSet(descriptorSets[i].transparent, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, &textures.glass.descriptor),
			};
			vkUpdateDescriptorSets(device, static_cast<uint32_t>(writeDescriptorSets.size()), writeDescriptorSets.data(), 0, nullptr);

			// updating with lights buffer
			descriptorBufferInfo.buffer = uniformBuffers[i].lights.handle;
			descriptorBufferInfo.range = sizeof(Light) * lights.size();

			// composition pass
			descriptorSetAllocInfo = vkt::initializers::descriptorSetAllocateInfo(descriptorPool, &descriptorSetLayouts.composition, 1);
			VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &descriptorSetAllocInfo, &descriptorSets[i].composition));
			writeDescriptorSets =
			{
				vkt::initializers::writeDescriptorSet(descriptorSets[i].composition, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , 0, &textureDescriptorPosition),
				vkt::initializers::writeDescriptorSet(descriptorSets[i].composition, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , 1, &textureDescriptorNormal),
				vkt::initializers::writeDescriptorSet(descriptorSets[i].composition, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER , 2, &textureDescriptorAlbedo),
				vkt::initializers::writeDescriptorSet(descriptorSets[i].composition, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,   3, &descriptorBufferInfo),
			};
			vkUpdateDescriptorSets(device, static_cast<uint32_t>(writeDescriptorSets.size()), writeDescriptorSets.data(), 0, nullptr);
		}

	}

	void preparePipelines()
	{
		// offscreen scene rendering
		VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo = vkt::initializers::pipelineLayoutCreateInfo(&descriptorSetLayouts.scene, 1);
		VK_CHECK_RESULT(vkCreatePipelineLayout(device, &pipelineLayoutCreateInfo, nullptr, &pipelineLayouts.offscreen));

		// transparent forward pipeline
		pipelineLayoutCreateInfo = vkt::initializers::pipelineLayoutCreateInfo(&descriptorSetLayouts.transparent, 1);
		VK_CHECK_RESULT(vkCreatePipelineLayout(device, &pipelineLayoutCreateInfo, nullptr, &pipelineLayouts.transparent));

		// composition passs
		pipelineLayoutCreateInfo = vkt::initializers::pipelineLayoutCreateInfo(&descriptorSetLayouts.composition, 1);
		VK_CHECK_RESULT(vkCreatePipelineLayout(device, &pipelineLayoutCreateInfo, nullptr, &pipelineLayouts.composition));

		// pipelines common state
		VkPipelineInputAssemblyStateCreateInfo inputAssemblyState = vkt::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, 0, VK_FALSE);
		VkPipelineRasterizationStateCreateInfo rasterizationState = vkt::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_BACK_BIT, VK_FRONT_FACE_COUNTER_CLOCKWISE, 0);
		VkPipelineDepthStencilStateCreateInfo depthStencilState = vkt::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
		VkPipelineViewportStateCreateInfo viewportState = vkt::initializers::pipelineViewportStateCreateInfo(1, 1, 0);
		VkPipelineMultisampleStateCreateInfo multisampleState = vkt::initializers::pipelineMultisampleStateCreateInfo(VK_SAMPLE_COUNT_1_BIT, 0);
		
		std::vector<VkDynamicState> dynamicStateEnables{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
		VkPipelineDynamicStateCreateInfo dynamicState = vkt::initializers::pipelineDynamicStateCreateInfo(dynamicStateEnables);
		
		// offscreen, will fill g buffer

		std::array<VkFormat, 3> gBufferFormats
		{
			attachments.position.format,
			attachments.normal.format,
			attachments.albedo.format,
		};

		std::array<VkPipelineColorBlendAttachmentState, 3> gBufferBlendStates
		{
			vkt::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE),
			vkt::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE),
			vkt::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE),
		};

		VkPipelineColorBlendStateCreateInfo colorBlendState = vkt::initializers::pipelineColorBlendStateCreateInfo(
			static_cast<uint32_t>(gBufferBlendStates.size()),
			gBufferBlendStates.data()
		);

		VkPipelineRenderingCreateInfoKHR pipelineRenderingCreateInfo
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR,
			.colorAttachmentCount = static_cast<uint32_t>(gBufferFormats.size()),
			.pColorAttachmentFormats = gBufferFormats.data(),
			.depthAttachmentFormat = depthFormat,
			.stencilAttachmentFormat = depthFormat
		};

		std::array<VkPipelineShaderStageCreateInfo, 2> shaderStages{};
		// final fullscreen pass pipelne

		VkGraphicsPipelineCreateInfo graphicsPipelineCreateInfo = vkt::initializers::pipelineCreateInfo();
		graphicsPipelineCreateInfo.pNext = &pipelineRenderingCreateInfo;
		graphicsPipelineCreateInfo.pInputAssemblyState = &inputAssemblyState;
		graphicsPipelineCreateInfo.pRasterizationState = &rasterizationState;
		graphicsPipelineCreateInfo.pColorBlendState = &colorBlendState;
		graphicsPipelineCreateInfo.pMultisampleState = &multisampleState;
		graphicsPipelineCreateInfo.pViewportState = &viewportState;
		graphicsPipelineCreateInfo.pDepthStencilState = &depthStencilState;
		graphicsPipelineCreateInfo.pDynamicState = &dynamicState;
		graphicsPipelineCreateInfo.stageCount = static_cast<uint32_t>(shaderStages.size());
		graphicsPipelineCreateInfo.pStages = shaderStages.data();
		graphicsPipelineCreateInfo.pVertexInputState = vkglTF::Vertex::getPipelineVertexInputState({ vkglTF::VertexComponent::Position, vkglTF::VertexComponent::Color, vkglTF::VertexComponent::Normal, vkglTF::VertexComponent::UV });
		graphicsPipelineCreateInfo.layout = pipelineLayouts.offscreen;

		shaderStages[0] =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = loadSPIRVShader(getShadersPath() + "subpasses/gbuffer.vert.spv"),
			.pName = "main"
		};
		assert(shaderStages[0].module != VK_NULL_HANDLE);

		shaderStages[1] =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = loadSPIRVShader(getShadersPath() + "subpasses/gbuffer.frag.spv"),
			.pName = "main"
		};
		assert(shaderStages[1].module != VK_NULL_HANDLE);
		VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &graphicsPipelineCreateInfo, nullptr, &pipelines.offscreen));

		vkDestroyShaderModule(device, shaderStages[0].module, nullptr);
		vkDestroyShaderModule(device, shaderStages[1].module, nullptr);

		// composition pass - reads from the g buffer and writes to the swap chain
		VkPipelineColorBlendAttachmentState swapChainBlendState = vkt::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE);
		colorBlendState.attachmentCount = 1;
		colorBlendState.pAttachments = &swapChainBlendState;

		pipelineRenderingCreateInfo.colorAttachmentCount = 1;
		pipelineRenderingCreateInfo.pColorAttachmentFormats = &swapChain.colorFormat;

		VkPipelineVertexInputStateCreateInfo emptyInputState{ .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
		rasterizationState.cullMode = VK_CULL_MODE_NONE;
		depthStencilState.depthTestEnable = VK_FALSE;
		depthStencilState.depthWriteEnable = VK_FALSE;

		graphicsPipelineCreateInfo.pVertexInputState = &emptyInputState;
		graphicsPipelineCreateInfo.layout = pipelineLayouts.composition;

		shaderStages[0] =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = loadSPIRVShader(getShadersPath() + "subpasses/composition.vert.spv"),
			.pName = "main"
		};
		assert(shaderStages[0].module != VK_NULL_HANDLE);

		shaderStages[1] =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = loadSPIRVShader(getShadersPath() + "subpasses/composition.frag.spv"),
			.pName = "main"
		};
		assert(shaderStages[1].module != VK_NULL_HANDLE);

		VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &graphicsPipelineCreateInfo, nullptr, &pipelines.composition));

		vkDestroyShaderModule(device, shaderStages[0].module, nullptr);
		vkDestroyShaderModule(device, shaderStages[1].module, nullptr);

		// transparent forward pass with alpha blending in the swap chain
		swapChainBlendState.blendEnable = VK_TRUE;
		swapChainBlendState.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		swapChainBlendState.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		swapChainBlendState.colorBlendOp = VK_BLEND_OP_ADD;
		swapChainBlendState.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		swapChainBlendState.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
		swapChainBlendState.alphaBlendOp = VK_BLEND_OP_ADD;
		swapChainBlendState.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

		rasterizationState.cullMode = VK_CULL_MODE_NONE;
		depthStencilState.depthTestEnable = VK_TRUE;
		depthStencilState.depthWriteEnable = VK_TRUE;


		graphicsPipelineCreateInfo.pVertexInputState = vkglTF::Vertex::getPipelineVertexInputState({ vkglTF::VertexComponent::Position, vkglTF::VertexComponent::Color, vkglTF::VertexComponent::Normal, vkglTF::VertexComponent::UV });
		graphicsPipelineCreateInfo.layout = pipelineLayouts.transparent;

		shaderStages[0] =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = loadSPIRVShader(getShadersPath() + "subpasses/transparent.vert.spv"),
			.pName = "main"
		};
		assert(shaderStages[0].module != VK_NULL_HANDLE);

		shaderStages[1] =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = loadSPIRVShader(getShadersPath() + "subpasses/transparent.frag.spv"),
			.pName = "main"
		};
		assert(shaderStages[1].module != VK_NULL_HANDLE);

		VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &graphicsPipelineCreateInfo, nullptr, &pipelines.transparent));
	
		vkDestroyShaderModule(device, shaderStages[0].module, nullptr);
		vkDestroyShaderModule(device, shaderStages[1].module, nullptr);
	}

	void prepareUniformBuffers()
	{
		VkBufferCreateInfo gBufferInfo = vkt::initializers::bufferCreateInfo(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sizeof(UBOGBuffer));
		VkBufferCreateInfo lightBufferInfo = vkt::initializers::bufferCreateInfo(VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, sizeof(Light) * lights.size());
		
		for(uint32_t i = 0; i < MAX_CONCURRENT_FRAMES; i++)
		{
			// g buffer
			VK_CHECK_RESULT(vkCreateBuffer(device, &gBufferInfo, nullptr, &uniformBuffers[i].GBuffer.handle));
			VkMemoryRequirements memoryReqs;
			vkGetBufferMemoryRequirements(device, uniformBuffers[i].GBuffer.handle, &memoryReqs);
			VkMemoryAllocateInfo memoryAllocateInfo = vkt::initializers::memoryAllocateInfo();
			memoryAllocateInfo.allocationSize = memoryReqs.size;
			memoryAllocateInfo.memoryTypeIndex = getMemoryTypeIndex(memoryReqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
			
			VK_CHECK_RESULT(vkAllocateMemory(device, &memoryAllocateInfo, nullptr, &uniformBuffers[i].GBuffer.memory));
			VK_CHECK_RESULT(vkBindBufferMemory(device, uniformBuffers[i].GBuffer.handle, uniformBuffers[i].GBuffer.memory, 0));
			VK_CHECK_RESULT(vkMapMemory(device, uniformBuffers[i].GBuffer.memory, 0, sizeof(UBOGBuffer), 0, (void**)&uniformBuffers[i].GBuffer.mapped));

			// lights
			VK_CHECK_RESULT(vkCreateBuffer(device, &lightBufferInfo, nullptr, &uniformBuffers[i].lights.handle));
			vkGetBufferMemoryRequirements(device, uniformBuffers[i].lights.handle, &memoryReqs);
			memoryAllocateInfo.allocationSize = memoryReqs.size;
			memoryAllocateInfo.memoryTypeIndex = getMemoryTypeIndex(memoryReqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

			VK_CHECK_RESULT(vkAllocateMemory(device, &memoryAllocateInfo, nullptr, &uniformBuffers[i].lights.memory));
			VK_CHECK_RESULT(vkBindBufferMemory(device, uniformBuffers[i].lights.handle, uniformBuffers[i].lights.memory, 0));
			VK_CHECK_RESULT(vkMapMemory(device, uniformBuffers[i].lights.memory, 0, (sizeof(Light) * lights.size()), 0, (void**)&uniformBuffers[i].lights.mapped));
		}
	}

	void updateUniformBuffers()
	{
		memcpy(uniformBuffers[currentFrame].lights.mapped, lights.data(), lights.size() * sizeof(Light));

		uboGbBuffer.projection = camera.matrices.perspective;
		uboGbBuffer.view = camera.matrices.view;
		uboGbBuffer.model = glm::mat4(1.0f);
		memcpy(uniformBuffers[currentFrame].GBuffer.mapped, &uboGbBuffer, sizeof(UBOGBuffer));
	}

	void initLights()
	{
		std::random_device randomDevice;
		std::default_random_engine randomGenerator(randomDevice());
		std::uniform_real_distribution<float> randomDistribution(-1.0f, 1.0f);
		std::uniform_real_distribution<float> randomColor(0.0f, 0.5f);

		for(auto& light : lights)
		{
			light.position = glm::vec4(
				randomDistribution(randomGenerator) * 8.0f,
				0.25f + std::abs(randomDistribution(randomGenerator)) * 4,
				randomDistribution(randomGenerator) * 8.0f,
				1.0f
			);

			light.color = glm::vec3(randomColor(randomGenerator), randomColor(randomGenerator),randomColor(randomGenerator)) * 2.0f;

			light.radius = 1.0f + std::abs(randomDistribution(randomGenerator));
		}
	}

	void prepare()
	{
		VulkanExampleBase::prepare();

		createSyncronizationPrimitives();
		createCommandBuffers();
		prepareUniformBuffers();
		loadAssets();
		initLights();
		setupDescriptors();
		preparePipelines();
		prepared = true;
	}

	virtual void render()
	{
		if(!prepared)
		{
			return;
		}

		updateOverlay();
		updateUniformBuffers();

		{
			vkWaitForFences(device, 1, &waitFences[currentFrame], VK_TRUE, UINT64_MAX);
			VK_CHECK_RESULT(vkResetFences(device, 1, &waitFences[currentFrame]));

			uint32_t imageIndex{ 0 };
			VkResult result = vkAcquireNextImageKHR(device, swapChain.swapChain, UINT64_MAX, presentCompleteSemaphores[currentFrame], VK_NULL_HANDLE, &imageIndex);
			if(result == VK_ERROR_OUT_OF_DATE_KHR)
			{
				windowResize();
				return;
			}
			else if((result != VK_SUCCESS) && (result != VK_SUBOPTIMAL_KHR))
			{
				throw "could not acquire next swap chain image";
			}
			
			vkResetCommandBuffer(commandBuffers[currentFrame], 0);
			VkCommandBufferBeginInfo commandBufferBeginInfo = vkt::initializers::commandBufferBeginInfo();
			const VkCommandBuffer commandBuffer = commandBuffers[currentFrame];
			VK_CHECK_RESULT(vkBeginCommandBuffer(commandBuffer, &commandBufferBeginInfo));

			VkViewport viewport = vkt::initializers::viewport((float)width, (float)height, 0.0f, 1.0f);
			VkRect2D scissor = vkt::initializers::rect2D(width, height, 0, 0);


			// pass 1 - offscreen
			for (auto& image : { attachments.position.image, attachments.normal.image, attachments.albedo.image })
			{
				vkt::tools::insertImageMemoryBarrier(
					commandBuffer,
					image,
					0,
					VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
					VK_IMAGE_LAYOUT_UNDEFINED,
					VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
					VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
					VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
					VkImageSubresourceRange{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }
				);
			}

			vkt::tools::insertImageMemoryBarrier(
				commandBuffer,
				depthStencil.image,
				0,
				VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
				VK_IMAGE_LAYOUT_UNDEFINED,
				VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
				VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
				VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
				VkImageSubresourceRange{ VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, 0, 1, 0, 1}
			);

			std::array<VkRenderingAttachmentInfo, 3> gBufferAttachments{};
			gBufferAttachments[0] =
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
				.imageView = attachments.position.view,
				.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ,
				.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
				.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
				.clearValue = {.color = { { 0.0f, 0.0f, 0.0f, 0.0f }}}
			};

			gBufferAttachments[1] =
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
				.imageView = attachments.normal.view,
				.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ,
				.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
				.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
				.clearValue = {.color = { { 0.0f, 0.0f, 0.0f, 0.0f }}}
			};

			gBufferAttachments[2] =
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
				.imageView = attachments.albedo.view,
				.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ,
				.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
				.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
				.clearValue = {.color = { { 0.0f, 0.0f, 0.0f, 0.0f }}}
			};

			VkRenderingAttachmentInfo depthStencilAttachment
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
				.imageView = depthStencil.view,
				.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
				.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
				.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
				.clearValue = {.depthStencil = { 1.0f, 0} }
			};

			VkRenderingInfo offscreenRenderingInfo
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
				.renderArea = { 0, 0, width, height },
				.layerCount = 1,
				.colorAttachmentCount = static_cast<uint32_t>(gBufferAttachments.size()),
				.pColorAttachments = gBufferAttachments.data(),
				.pDepthAttachment = &depthStencilAttachment,
				.pStencilAttachment = &depthStencilAttachment
			};

			vkCmdBeginRendering(commandBuffer, &offscreenRenderingInfo);
			vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
			vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

			// pass 1 - offscreen - fills gbuffer - position, normal, albedo
			vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.offscreen);
			vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayouts.offscreen, 0, 1, &descriptorSets[currentFrame].scene, 0, nullptr);
			models.scene.draw(commandBuffer);
			vkCmdEndRendering(commandBuffer);

			// g buffer barrier -> from shader_read_only optimal to texelFetch
			for (auto& image : { attachments.position.image, attachments.normal.image, attachments.albedo.image })
			{
				vkt::tools::insertImageMemoryBarrier(
					commandBuffer,
					image,
					VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
					VK_ACCESS_SHADER_READ_BIT,
					VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
					VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
					VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
					VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
					VkImageSubresourceRange{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }
				);
			}

			// pass 2 - composition - reads from position/normal/albedo and writes to the swap chain
			
			vkt::tools::insertImageMemoryBarrier(
				commandBuffer,
				swapChain.images[imageIndex],
				0,
				VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
				VK_IMAGE_LAYOUT_UNDEFINED,
				VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
				VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
				VkImageSubresourceRange{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }
			);

			VkRenderingAttachmentInfo swapChainAttachment
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
				.imageView = swapChain.imageViews[imageIndex],
				.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
				.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
				.clearValue = {.color = defaultClearColor }
			};

			depthStencilAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
			depthStencilAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

			VkRenderingInfo mainRenderingInfo
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
				.renderArea = { 0, 0, width, height },
				.layerCount = 1,
				.colorAttachmentCount = 1,
				.pColorAttachments = &swapChainAttachment,
				.pDepthAttachment = &depthStencilAttachment,
				.pStencilAttachment = &depthStencilAttachment
			};

			vkCmdBeginRendering(commandBuffer, &mainRenderingInfo);
			vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
			vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

			// composition pass
			vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.composition);
			vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayouts.composition, 0, 1, &descriptorSets[currentFrame].composition, 0, nullptr);
			vkCmdDraw(commandBuffer, 3, 1, 0, 0);

			vkCmdEndRendering(commandBuffer);

			vkt::tools::insertImageMemoryBarrier(
				commandBuffer,
				swapChain.images[imageIndex],
				VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
				VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
				VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
				VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
				VkImageSubresourceRange{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }
			);

			swapChainAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
			// pass 3 - transparent - reads from position and blends/writes to the swap chain

			vkCmdBeginRendering(commandBuffer, &mainRenderingInfo);
			vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
			vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

			vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.transparent);
			vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayouts.transparent, 0, 1, &descriptorSets[currentFrame].transparent, 0, nullptr);
			models.transparent.draw(commandBuffer);

			drawUI(commandBuffer);

			vkCmdEndRendering(commandBuffer);

			vkt::tools::insertImageMemoryBarrier(
				commandBuffer,
				swapChain.images[imageIndex],
				VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
				0,
				VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
				VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
				VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
				VkImageSubresourceRange{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }
			);

			VK_CHECK_RESULT(vkEndCommandBuffer(commandBuffer));

			VkPipelineStageFlags waitStageMask{ VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };

			VkSubmitInfo submitInfo
			{
				.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
				.waitSemaphoreCount = 1,
				.pWaitSemaphores = &presentCompleteSemaphores[currentFrame],
				.pWaitDstStageMask = &waitStageMask,
				.commandBufferCount = 1,
				.pCommandBuffers = &commandBuffer,
				.signalSemaphoreCount = 1,
				.pSignalSemaphores = &renderCompleteSemaphores[imageIndex]
			};
			VK_CHECK_RESULT(vkQueueSubmit(queue, 1, &submitInfo, waitFences[currentFrame]));

			VkPresentInfoKHR presentInfo
			{
				.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
				.waitSemaphoreCount = 1,
				.pWaitSemaphores = &renderCompleteSemaphores[imageIndex],
				.swapchainCount = 1,
				.pSwapchains = &swapChain.swapChain,
				.pImageIndices = &imageIndex
			};
			result = vkQueuePresentKHR(queue, &presentInfo);
			if((result == VK_ERROR_OUT_OF_DATE_KHR) || (result == VK_SUBOPTIMAL_KHR))
			{
				windowResize();
			}
			else if(result != VK_SUCCESS)
			{
				throw "could not present the image to the swap chain";
			}

			currentFrame = (currentFrame + 1) % MAX_CONCURRENT_FRAMES;
		}
	}

	virtual void OnUpdateUIOverlay(vkt::UIOverlay* overlay)
	{
		if(overlay->header("Subpasses"))
		{
			overlay->text("0: Deffered G-Buffer creation");
			overlay->text("1: Deffered composition");
			overlay->text("2: Forward transparency");
		}

		if(overlay->header("settings"))
		{
			if(overlay->button("Randomize Lights"))
			{
				initLights();
			}
		}
	}

public:
	struct
	{
		vkt::Texture2D glass;
	} textures;

	struct
	{
		vkglTF::Model scene;
		vkglTF::Model transparent;
	} models;
	
	struct UBOGBuffer
	{
		glm::mat4 projection;
		glm::mat4 model;
		glm::mat4 view;
	} uboGbBuffer;

	struct Light
	{
		glm::vec4 position;
		glm::vec3 color;
		float radius;
	};

	std::array<Light, 64> lights;

	struct UniformBuffers
	{
		struct : VulkanBuffer
		{
			uint8_t* mapped{ nullptr };
		} GBuffer, lights;
	};

	std::array<UniformBuffers, MAX_CONCURRENT_FRAMES> uniformBuffers;

	struct
	{
		VkPipeline offscreen;
		VkPipeline composition;
		VkPipeline transparent;
	} pipelines;

	struct 
	{
		VkPipelineLayout offscreen;
		VkPipelineLayout composition;
		VkPipelineLayout transparent;
	} pipelineLayouts;

	struct
	{
		VkDescriptorSetLayout scene;
		VkDescriptorSetLayout composition;
		VkDescriptorSetLayout transparent;
	} descriptorSetLayouts;

	struct DescriptorSets
	{
		VkDescriptorSet scene{ VK_NULL_HANDLE };
		VkDescriptorSet composition{ VK_NULL_HANDLE };
		VkDescriptorSet transparent{ VK_NULL_HANDLE };
	};

	std::array<DescriptorSets, MAX_CONCURRENT_FRAMES> descriptorSets;


};

VULKAN_EXAMPLE_MAIN()