#include "VulkanDynamicRenderingBase.hpp"
#include "VulkanglTFModel.h"

class VulkanExample : public VulkanExampleBaseDynamicRendering
{
public:
	struct FrameBufferAttachment
	{
		VkImage image{ VK_NULL_HANDLE };
		VkDeviceMemory memory{ VK_NULL_HANDLE };
		VkImageView view{ VK_NULL_HANDLE };
		VkFormat format;
		VkSampler sampler;
	};

public:

	VulkanExample() : VulkanExampleBaseDynamicRendering()
	{
		title = "Input Attachments";
		camera.type = Camera::CameraType::firstperson;
		camera.movementSpeed = 2.5f;
		camera.setPosition(glm::vec3(1.65f, 1.75f, -6.15f));
		camera.setRotation(glm::vec3(-12.75f, 380.0f, 0.0f));
		camera.setPerspective(60.0f, (float)width / (float)height, 0.1f, 256.0f);
		ui.subpass = 1;


	}

	~VulkanExample()
	{
		if(device)
		{
			vkDestroyImageView(device, attachments.color.view, nullptr);
			vkDestroyImage(device, attachments.color.image, nullptr);
			vkFreeMemory(device, attachments.color.memory, nullptr);

			vkDestroyImageView(device, attachments.depth.view, nullptr);
			vkDestroyImage(device, attachments.depth.image, nullptr);
			vkFreeMemory(device, attachments.depth.memory, nullptr);

			vkDestroyPipeline(device, pipelines.attachmentRead, nullptr);
			vkDestroyPipeline(device, pipelines.attachmentWrite, nullptr);

			vkDestroyPipelineLayout(device, pipelineLayouts.attachmentRead, nullptr);
			vkDestroyPipelineLayout(device, pipelineLayouts.attachmentWrite, nullptr);

			vkDestroyDescriptorSetLayout(device, descriptorSetLayouts.attachmentRead, nullptr);
			vkDestroyDescriptorSetLayout(device, descriptorSetLayouts.attachmentWrite, nullptr);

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

				vkDestroyBuffer(device, uniformBuffers[i].matrices.handle, nullptr);
				vkDestroyBuffer(device, uniformBuffers[i].params.handle, nullptr);

				vkFreeMemory(device, uniformBuffers[i].matrices.memory, nullptr);
				vkFreeMemory(device, uniformBuffers[i].params.memory, nullptr);
			}
		}
	}

	void clearAttachments(FrameBufferAttachment* attachment)
	{
		vkDestroyImageView(device, attachment->view, nullptr);
		vkDestroyImage(device, attachment->image, nullptr);
		vkFreeMemory(device, attachment->memory, nullptr);
	}

	void createAttachment(VkFormat format, VkImageUsageFlags usage, FrameBufferAttachment* attachment)
	{
		VkImageAspectFlags aspectMask = 0;
		VkImageLayout imageLayout;

		attachment->format = format;

		if(usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
		{
			aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		}

		if(usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)
		{
			aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
			imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		}

		VkImageCreateInfo imageCreateInfo = vkt::initializers::imageCreateInfo();
		imageCreateInfo.pNext = nullptr;
		imageCreateInfo.flags = 0;
		imageCreateInfo.imageType = VK_IMAGE_TYPE_2D;
		imageCreateInfo.format = format;
		imageCreateInfo.extent.width = this->width;
		imageCreateInfo.extent.height = this->height;
		imageCreateInfo.extent.depth = 1;
		imageCreateInfo.mipLevels = 1;
		imageCreateInfo.arrayLayers = 1;
		imageCreateInfo.samples = VK_SAMPLE_COUNT_1_BIT;
		imageCreateInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
		imageCreateInfo.usage = usage | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT;
		imageCreateInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		imageCreateInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		VK_CHECK_RESULT(vkCreateImage(device, &imageCreateInfo, nullptr, &attachment->image));

		VkMemoryAllocateInfo memoryAllocateInfo = vkt::initializers::memoryAllocateInfo();
		VkMemoryRequirements memoryReqs;
		vkGetImageMemoryRequirements(device, attachment->image, &memoryReqs);

		memoryAllocateInfo.allocationSize = memoryReqs.size;
		memoryAllocateInfo.memoryTypeIndex = getMemoryTypeIndex(memoryReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		VK_CHECK_RESULT(vkAllocateMemory(device, &memoryAllocateInfo, nullptr, &attachment->memory));
		VK_CHECK_RESULT(vkBindImageMemory(device, attachment->image, attachment->memory, 0));

		VkSamplerCreateInfo samplerCreateInfo = vkt::initializers::samplerCreateInfo();
		samplerCreateInfo.magFilter = VK_FILTER_NEAREST;
		samplerCreateInfo.minFilter = VK_FILTER_NEAREST;
		samplerCreateInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
		samplerCreateInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerCreateInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerCreateInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerCreateInfo.maxAnisotropy = 1.0f;
		samplerCreateInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
		VK_CHECK_RESULT(vkCreateSampler(device, &samplerCreateInfo, nullptr, &attachment->sampler));


		VkImageViewCreateInfo imageViewCreateInfo = vkt::initializers::imageViewCreateInfo();
		imageViewCreateInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
		imageViewCreateInfo.format = format;
		imageViewCreateInfo.subresourceRange = {};
		imageViewCreateInfo.subresourceRange.aspectMask = aspectMask;
		imageViewCreateInfo.subresourceRange.baseMipLevel = 0;
		imageViewCreateInfo.subresourceRange.levelCount = 1;
		imageViewCreateInfo.subresourceRange.baseArrayLayer = 0;
		imageViewCreateInfo.subresourceRange.layerCount = 1;
		imageViewCreateInfo.image = attachment->image;
		VK_CHECK_RESULT(vkCreateImageView(device, &imageViewCreateInfo, nullptr, &attachment->view));
	}

	void setupFramebuffer()
	{
		// Framebuffer/attachments needs to be reacreated if the window is resized
		if(attachmentSize.width != this->width || attachmentSize.height != this->height)
		{
			attachmentSize = { this->width, this->height };

			clearAttachments(&attachments.color);
			clearAttachments(&attachments.depth);

			createAttachment(colorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, &attachments.color);
			createAttachment(depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, &attachments.depth);
		}
	}

	void loadAssets()
	{
		const uint32_t glTFLoadingFlags = vkglTF::FileLoadingFlags::PreTransformVertices | vkglTF::FileLoadingFlags::PreMultiplyVertexColors | vkglTF::FileLoadingFlags::FlipY;
		scene.loadFromFile(getAssetPath() + "models/treasure_smooth.gltf", vulkanDevice, queue, glTFLoadingFlags);
	}

	void updateAttachmentReadDescriptors(uint32_t index)
	{
		// image descriptors for the input attachments read by the shader
		std::vector<VkDescriptorImageInfo> descriptors
		{
			vkt::initializers::descriptorImageInfo(VK_NULL_HANDLE, attachments.color.view, VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR),
			vkt::initializers::descriptorImageInfo(VK_NULL_HANDLE, attachments.depth.view, VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR)
		};

		VkDescriptorBufferInfo descriptorBufferInfo
		{
			.buffer = uniformBuffers[index].params.handle,
			.range = sizeof(UBOParams)
		};

		std::vector<VkWriteDescriptorSet> writeDescriptorsSets
		{
			// binding 0 = color input attachment
			vkt::initializers::writeDescriptorSet(uniformBuffers[index].attachmentReadDescriptorSet, VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 0, &descriptors[0]),
			// binding 1 = depth input atachment
			vkt::initializers::writeDescriptorSet(uniformBuffers[index].attachmentReadDescriptorSet, VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1, &descriptors[1]),
			// binding 2 = display parameters uniform buffer
			vkt::initializers::writeDescriptorSet(uniformBuffers[index].attachmentReadDescriptorSet, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2, &descriptorBufferInfo),
		};
		vkUpdateDescriptorSets(device, static_cast<uint32_t>(writeDescriptorsSets.size()), writeDescriptorsSets.data(), 0, nullptr);
	}

	void setupDescriptors()
	{
		std::vector<VkDescriptorPoolSize> poolSizes =
		{
			vkt::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, MAX_CONCURRENT_FRAMES * 2),
			vkt::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, MAX_CONCURRENT_FRAMES * 2)
		};
		VkDescriptorPoolCreateInfo descriptorPoolInfo = vkt::initializers::descriptorPoolCreateInfo(static_cast<uint32_t>(poolSizes.size()), poolSizes.data(), MAX_CONCURRENT_FRAMES * 2);
		VK_CHECK_RESULT(vkCreateDescriptorPool(device, &descriptorPoolInfo, nullptr, &descriptorPool));

		// attachment writes
		std::vector<VkDescriptorSetLayoutBinding> setLayoutBindings
		{
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT, 0)
		};
		VkDescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo = vkt::initializers::descriptorSetLayoutCreateInfo(setLayoutBindings);
		VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &descriptorSetLayoutCreateInfo, nullptr, &descriptorSetLayouts.attachmentWrite));

		// attachment Reads
		setLayoutBindings = 
		{
			// binding 0 = color input attachments
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, VK_SHADER_STAGE_FRAGMENT_BIT, 0),
			// binding 1 = depth input attachment
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
			// binding 2 = display parameters uniform buffer
			vkt::initializers::descriptorSetlayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_FRAGMENT_BIT, 2),
		};
		descriptorSetLayoutCreateInfo = vkt::initializers::descriptorSetLayoutCreateInfo(setLayoutBindings);
		VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &descriptorSetLayoutCreateInfo, nullptr, &descriptorSetLayouts.attachmentRead));

		for(auto i = 0; i < uniformBuffers.size(); i++)
		{
			VkDescriptorSetAllocateInfo descriptorSetAllocateInfo = vkt::initializers::descriptorSetAllocateInfo(descriptorPool, &descriptorSetLayouts.attachmentWrite, 1);
			VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &descriptorSetAllocateInfo, &uniformBuffers[i].attachmentWriteDescriptorSet));

			VkDescriptorBufferInfo descriptorBufferInfo
			{
				.buffer = uniformBuffers[i].matrices.handle,
				.range = sizeof(UBOMatrices)
			};

			std::vector<VkWriteDescriptorSet> writeDescriptorSet
			{
				vkt::initializers::writeDescriptorSet(uniformBuffers[i].attachmentWriteDescriptorSet, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &descriptorBufferInfo)
			};
			vkUpdateDescriptorSets(device, static_cast<uint32_t>(writeDescriptorSet.size()), writeDescriptorSet.data(), 0, nullptr);

			descriptorSetAllocateInfo = vkt::initializers::descriptorSetAllocateInfo(descriptorPool, &descriptorSetLayouts.attachmentRead, 1);
			VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &descriptorSetAllocateInfo, &uniformBuffers[i].attachmentReadDescriptorSet));
			updateAttachmentReadDescriptors(i);
		}
	}

	void prepareUniformBuffers()
	{
		VkBufferCreateInfo matricesBufferInfo = vkt::initializers::bufferCreateInfo(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sizeof(UBOMatrices));
		VkBufferCreateInfo paramsBufferInfo = vkt::initializers::bufferCreateInfo(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sizeof(UBOParams));

		for(uint32_t i = 0; i < MAX_CONCURRENT_FRAMES; i++)
		{
			// matrices
			VK_CHECK_RESULT(vkCreateBuffer(device, &matricesBufferInfo, nullptr, &uniformBuffers[i].matrices.handle));
			VkMemoryRequirements memoryReqs;
			vkGetBufferMemoryRequirements(device, uniformBuffers[i].matrices.handle, &memoryReqs);
			VkMemoryAllocateInfo memoryAllocateInfo = vkt::initializers::memoryAllocateInfo();
			memoryAllocateInfo.allocationSize = memoryReqs.size;
			memoryAllocateInfo.memoryTypeIndex = getMemoryTypeIndex(memoryReqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

			VK_CHECK_RESULT(vkAllocateMemory(device, &memoryAllocateInfo, nullptr, &uniformBuffers[i].matrices.memory));
			VK_CHECK_RESULT(vkBindBufferMemory(device, uniformBuffers[i].matrices.handle, uniformBuffers[i].matrices.memory, 0));
			VK_CHECK_RESULT(vkMapMemory(device, uniformBuffers[i].matrices.memory, 0, sizeof(UBOMatrices), 0, (void**)&uniformBuffers[i].matrices.mapped));

			// params
			VK_CHECK_RESULT(vkCreateBuffer(device, &paramsBufferInfo, nullptr, &uniformBuffers[i].params.handle));
			vkGetBufferMemoryRequirements(device, uniformBuffers[i].params.handle, &memoryReqs);
			memoryAllocateInfo.allocationSize = memoryReqs.size;
			memoryAllocateInfo.memoryTypeIndex = getMemoryTypeIndex(memoryReqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

			VK_CHECK_RESULT(vkAllocateMemory(device, &memoryAllocateInfo, nullptr, &uniformBuffers[i].params.memory));
			VK_CHECK_RESULT(vkBindBufferMemory(device, uniformBuffers[i].params.handle, uniformBuffers[i].params.memory, 0));
			VK_CHECK_RESULT(vkMapMemory(device, uniformBuffers[i].params.memory, 0, sizeof(UBOParams), 0, (void**)&uniformBuffers[i].params.mapped));
		}
	}

	void updateUniformBuffers()
	{
		uboMatrices.projection = camera.matrices.perspective;
		uboMatrices.view = camera.matrices.view;
		uboMatrices.model = glm::mat4(1.0f);
		memcpy(uniformBuffers[currentFrame].matrices.mapped, &uboMatrices, sizeof(UBOMatrices));
		memcpy(uniformBuffers[currentFrame].params.mapped, &uboParams, sizeof(UBOParams));
	}
	
	void preparePipelines()
	{
		VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo = vkt::initializers::pipelineLayoutCreateInfo(&descriptorSetLayouts.attachmentWrite, 1);
		VK_CHECK_RESULT(vkCreatePipelineLayout(device, &pipelineLayoutCreateInfo, nullptr, &pipelineLayouts.attachmentWrite));

		pipelineLayoutCreateInfo = vkt::initializers::pipelineLayoutCreateInfo(&descriptorSetLayouts.attachmentRead, 1);
		VK_CHECK_RESULT(vkCreatePipelineLayout(device, &pipelineLayoutCreateInfo, nullptr, &pipelineLayouts.attachmentRead));

		VkPipelineInputAssemblyStateCreateInfo inputAssemblyState = vkt::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, 0, VK_FALSE);
		VkPipelineRasterizationStateCreateInfo rasterizationState = vkt::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_BACK_BIT, VK_FRONT_FACE_COUNTER_CLOCKWISE, 0);
		std::array<VkPipelineColorBlendAttachmentState, 2> colorBlendAttachmentState
		{
			vkt::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE),
			vkt::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE)
		};

		VkPipelineColorBlendStateCreateInfo colorBlendState = vkt::initializers::pipelineColorBlendStateCreateInfo(
			static_cast<uint32_t>(colorBlendAttachmentState.size()),
			colorBlendAttachmentState.data()
		);

		VkPipelineDepthStencilStateCreateInfo depthStencilState = vkt::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
		VkPipelineViewportStateCreateInfo viewportState = vkt::initializers::pipelineViewportStateCreateInfo(1, 1, 0);
		VkPipelineMultisampleStateCreateInfo multisampleState = vkt::initializers::pipelineMultisampleStateCreateInfo(VK_SAMPLE_COUNT_1_BIT, 0);
		std::vector<VkDynamicState> dynamicStateEnables{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
		VkPipelineDynamicStateCreateInfo dynamicState = vkt::initializers::pipelineDynamicStateCreateInfo(dynamicStateEnables);

		std::array<VkFormat, 2> colorAttachmentFormats
		{
			swapChain.colorFormat, // colorAttachments[0]: swap chain - pass 2 writes here
			colorFormat            // colorAttachments[1]: attachments.color pass 1 writes here, pass 2 reads from here
		};

		VkPipelineRenderingCreateInfoKHR pipelineRenderingCreateInfo
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
			.colorAttachmentCount = static_cast<uint32_t>(colorAttachmentFormats.size()),
			.pColorAttachmentFormats = colorAttachmentFormats.data(),
			.depthAttachmentFormat = depthFormat,
			.stencilAttachmentFormat = (depthFormat >= VK_FORMAT_D16_UNORM_S8_UINT) ? depthFormat : VK_FORMAT_UNDEFINED
		};

		std::array<VkPipelineShaderStageCreateInfo, 2> shaderStages{};

		shaderStages[0] =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = loadSPIRVShader(getShadersPath() + "inputattachments/attachmentwrite.vert.spv"),
			.pName = "main"
		};
		assert(shaderStages[0].module != VK_NULL_HANDLE);

		shaderStages[1] =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = loadSPIRVShader(getShadersPath() + "inputattachments/attachmentwrite.frag.spv"),
			.pName = "main"
		};
		assert(shaderStages[1].module != VK_NULL_HANDLE);

		std::array<uint32_t, 2> writeLocations{ VK_ATTACHMENT_UNUSED, 0 };
		VkRenderingAttachmentLocationInfoKHR writeLocationsInfo
		{
			.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_LOCATION_INFO_KHR,
			.colorAttachmentCount = static_cast<uint32_t>(writeLocations.size()),
			.pColorAttachmentLocations = writeLocations.data()
		};
		pipelineRenderingCreateInfo.pNext = &writeLocationsInfo;

		VkGraphicsPipelineCreateInfo graphicspipelineCreateInfo = vkt::initializers::pipelineCreateInfo();
		graphicspipelineCreateInfo.pNext = &pipelineRenderingCreateInfo;
		graphicspipelineCreateInfo.stageCount = static_cast<uint32_t>(shaderStages.size());
		graphicspipelineCreateInfo.pStages = shaderStages.data();
		graphicspipelineCreateInfo.pVertexInputState = vkglTF::Vertex::getPipelineVertexInputState({ vkglTF::VertexComponent::Position, vkglTF::VertexComponent::Color, vkglTF::VertexComponent::Normal });
		graphicspipelineCreateInfo.pInputAssemblyState = &inputAssemblyState;
		graphicspipelineCreateInfo.pViewportState = &viewportState;
		graphicspipelineCreateInfo.pRasterizationState = &rasterizationState;
		graphicspipelineCreateInfo.pMultisampleState = &multisampleState;
		graphicspipelineCreateInfo.pDepthStencilState = &depthStencilState;
		graphicspipelineCreateInfo.pColorBlendState = &colorBlendState;
		graphicspipelineCreateInfo.pDynamicState = &dynamicState;
		graphicspipelineCreateInfo.layout = pipelineLayouts.attachmentWrite;

		VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &graphicspipelineCreateInfo, nullptr, &pipelines.attachmentWrite));

		vkDestroyShaderModule(device, shaderStages[0].module, nullptr);
		vkDestroyShaderModule(device, shaderStages[1].module, nullptr);

		VkPipelineVertexInputStateCreateInfo emptyInputStateCreateInfo{};
		emptyInputStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

		graphicspipelineCreateInfo.pVertexInputState = &emptyInputStateCreateInfo;
		rasterizationState.cullMode = VK_CULL_MODE_NONE;
		depthStencilState.depthWriteEnable = VK_FALSE;

		shaderStages[0] =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = loadSPIRVShader(getShadersPath() + "inputattachments/attachmentread.vert.spv"),
			.pName = "main"
		};
		assert(shaderStages[0].module != VK_NULL_HANDLE);

		shaderStages[1] =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = loadSPIRVShader(getShadersPath() + "inputattachments/attachmentread.frag.spv"),
			.pName = "main"
		};
		assert(shaderStages[1].module != VK_NULL_HANDLE);

		std::array<uint32_t, 2> readLocations{ 0, VK_ATTACHMENT_UNUSED };
		VkRenderingAttachmentLocationInfoKHR readLocationInfo
		{
			.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_LOCATION_INFO_KHR,
			.colorAttachmentCount = static_cast<uint32_t>(readLocations.size()),
			.pColorAttachmentLocations = readLocations.data()
		};

		std::array<uint32_t, 2> colorAttachmentIndices{ VK_ATTACHMENT_UNUSED, 0 };
		uint32_t depthInputAttachmentIndex = 1;
		VkRenderingInputAttachmentIndexInfoKHR inputAttachmentIndexInfo
		{
			.sType = VK_STRUCTURE_TYPE_RENDERING_INPUT_ATTACHMENT_INDEX_INFO_KHR,
			.pNext = &readLocationInfo,
			.colorAttachmentCount = static_cast<uint32_t>(colorAttachmentIndices.size()),
			.pColorAttachmentInputIndices = colorAttachmentIndices.data(),
			.pDepthInputAttachmentIndex = &depthInputAttachmentIndex,
			.pStencilInputAttachmentIndex = nullptr
		};

		pipelineRenderingCreateInfo.pNext = &inputAttachmentIndexInfo;
		graphicspipelineCreateInfo.layout = pipelineLayouts.attachmentRead;

		VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &graphicspipelineCreateInfo, nullptr, &pipelines.attachmentRead));

		vkDestroyShaderModule(device, shaderStages[0].module, nullptr);
		vkDestroyShaderModule(device, shaderStages[1].module, nullptr);
	}

	void prepare() override
	{
		VulkanExampleBase::prepare();

		vkCmdSetRenderingAttachmentLocationsKHR = reinterpret_cast<PFN_vkCmdSetRenderingAttachmentLocationsKHR>(
			vkGetDeviceProcAddr(device, "vkCmdSetRenderingAttachmentLocationsKHR")
			);
		vkCmdSetRenderingInputAttachmentIndicesKHR = reinterpret_cast<PFN_vkCmdSetRenderingInputAttachmentIndicesKHR>(
			vkGetDeviceProcAddr(device, "vkCmdSetRenderingInputAttachmentIndicesKHR")
			);

		assert(vkCmdSetRenderingAttachmentLocationsKHR != nullptr);
		assert(vkCmdSetRenderingInputAttachmentIndicesKHR != nullptr);

		createSyncronizationPrimitives();
		createCommandBuffers();
		prepareUniformBuffers();
		loadAssets();
		setupDescriptors();
		preparePipelines();
		prepared = true;
	}


	void windowResized() override
	{
		clearAttachments(&attachments.color);
		clearAttachments(&attachments.depth);

		createAttachment(colorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, &attachments.color);
		createAttachment(depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, &attachments.depth);

		for (uint32_t i = 0; i < MAX_CONCURRENT_FRAMES; i++)
		{
			updateAttachmentReadDescriptors(i);
		}
		preparePipelines();
	}

	virtual void render()
	{
		if (!prepared)
		{
			return;
		}
		updateOverlay();
		updateUniformBuffers();
		{
			vkWaitForFences(device, 1, &waitFences[currentFrame], VK_TRUE, UINT64_MAX);

			uint32_t imageIndex{ 0 };
			VkResult result = vkAcquireNextImageKHR(device, swapChain.swapChain, UINT64_MAX, presentCompleteSemaphores[currentFrame], VK_NULL_HANDLE, &imageIndex);
			if (result == VK_ERROR_OUT_OF_DATE_KHR)
			{
				windowResize();
				return;
			}
			else if ((result != VK_SUCCESS) && (result != VK_SUBOPTIMAL_KHR))
			{
				throw "could not acquire next swap chain image";
			}

			VK_CHECK_RESULT(vkResetFences(device, 1, &waitFences[currentFrame]));

			vkResetCommandBuffer(commandBuffers[currentFrame], 0);
			VkCommandBufferBeginInfo commandBufferBeginInfo = vkt::initializers::commandBufferBeginInfo();
			const VkCommandBuffer commandBuffer = commandBuffers[currentFrame];
			VK_CHECK_RESULT(vkBeginCommandBuffer(commandBuffer, &commandBufferBeginInfo));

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

			vkt::tools::insertImageMemoryBarrier(
				commandBuffer,
				attachments.color.image,
				0,
				VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
				VK_IMAGE_LAYOUT_UNDEFINED,
				VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR,
				VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
				VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
				VkImageSubresourceRange{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }
			);

			vkt::tools::insertImageMemoryBarrier(
				commandBuffer,
				attachments.depth.image,
				0,
				VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
				VK_IMAGE_LAYOUT_UNDEFINED,
				VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR,
				VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
				VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
				VkImageSubresourceRange{ VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, 0, 1, 0, 1 }
			);

			std::array<VkRenderingAttachmentInfo, 2> colorAttachments{};

			colorAttachments[0] =
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
				.imageView = swapChain.imageViews[imageIndex],
				.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
				.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
				.clearValue = {.color = defaultClearColor }
			};

			colorAttachments[1] =
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
				.imageView = attachments.color.view,
				.imageLayout = VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR,
				.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
				.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
				.clearValue = {.color = defaultClearColor }
			};

			VkRenderingAttachmentInfo depthStencilAttachment
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
				.imageView = attachments.depth.view,
				.imageLayout = VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR,
				.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
				.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
				.clearValue = {.depthStencil = {1.0f, 0 } }
			};

			VkRenderingInfo renderingInfo
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
				.renderArea = { 0, 0, width, height },
				.layerCount = 1,
				.colorAttachmentCount = static_cast<uint32_t>(colorAttachments.size()),
				.pColorAttachments = colorAttachments.data(),
				.pDepthAttachment = &depthStencilAttachment,
				.pStencilAttachment = (depthFormat >= VK_FORMAT_D16_UNORM_S8_UINT) ? &depthStencilAttachment : nullptr
			};

			vkCmdBeginRendering(commandBuffer, &renderingInfo);

			VkViewport viewport = vkt::initializers::viewport((float)width, (float)height, 0.0f, 1.0f);
			vkCmdSetViewport(commandBuffer, 0, 1, &viewport);

			VkRect2D scissor = vkt::initializers::rect2D(width, height, 0, 0);
			vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

			// First subpass: writes scene to colorAttachments[1] and depth
			{
				vkt::debugutils::cmdBeginLabel(commandBuffer, "subpass 0: writing attachment", { 1.0f, 0.78f, 0.05f, 1.0f });

				std::array<uint32_t, 2> writeLocations{ VK_ATTACHMENT_UNUSED, 0 };
				VkRenderingAttachmentLocationInfoKHR writeLocationInfo
				{
					.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_LOCATION_INFO_KHR,
					.colorAttachmentCount = static_cast<uint32_t>(writeLocations.size()),
					.pColorAttachmentLocations = writeLocations.data()
				};
				vkCmdSetRenderingAttachmentLocationsKHR(commandBuffer, &writeLocationInfo);

				vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.attachmentWrite);
				vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayouts.attachmentWrite, 0, 1, &uniformBuffers[currentFrame].attachmentWriteDescriptorSet, 0, nullptr);
				scene.draw(commandBuffer);

				vkt::debugutils::cmdEndLabel(commandBuffer);
			}

			VkMemoryBarrier2 memoryBarrier
			{
				.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
				.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
				.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
				.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
				.dstAccessMask = VK_ACCESS_2_INPUT_ATTACHMENT_READ_BIT
			};

			VkDependencyInfo dependencyInfo
			{
				.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
				.dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT,
				.memoryBarrierCount = 1,
				.pMemoryBarriers = &memoryBarrier
			};

			vkCmdPipelineBarrier2(commandBuffer, &dependencyInfo);

			// Second subpass: reads from attachments via Local Read and writes to swapchain (colorAttachments[0])
			{
				vkt::debugutils::cmdBeginLabel(commandBuffer, "subpass 1: reading attachments", { 0.0f, 0.5f, 1.0f, 1.0f });

				std::array<uint32_t, 2> readLocations{ 0, VK_ATTACHMENT_UNUSED };
				VkRenderingAttachmentLocationInfoKHR readLocationInfo
				{
					.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_LOCATION_INFO_KHR,
					.colorAttachmentCount = static_cast<uint32_t>(readLocations.size()),
					.pColorAttachmentLocations = readLocations.data()
				};
				vkCmdSetRenderingAttachmentLocationsKHR(commandBuffer, &readLocationInfo);

				std::array<uint32_t, 2> colorAttachmentIndices{ VK_ATTACHMENT_UNUSED, 0 };
				uint32_t depthInputAttachmentIndex = 1;
				VkRenderingInputAttachmentIndexInfoKHR inputAttachmentIndexInfo{
					.sType = VK_STRUCTURE_TYPE_RENDERING_INPUT_ATTACHMENT_INDEX_INFO_KHR,
					.colorAttachmentCount = static_cast<uint32_t>(colorAttachmentIndices.size()),
					.pColorAttachmentInputIndices = colorAttachmentIndices.data(),
					.pDepthInputAttachmentIndex = &depthInputAttachmentIndex,
					.pStencilInputAttachmentIndex = nullptr
				};
				vkCmdSetRenderingInputAttachmentIndicesKHR(commandBuffer, &inputAttachmentIndexInfo);

				vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.attachmentRead);
				vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayouts.attachmentRead, 0, 1, &uniformBuffers[currentFrame].attachmentReadDescriptorSet, 0, nullptr);
				vkCmdDraw(commandBuffer, 3, 1, 0, 0);

				vkt::debugutils::cmdEndLabel(commandBuffer);
			}

			vkCmdEndRendering(commandBuffer);
			
			// ui dynamic rendering
			VkRenderingAttachmentInfo uiColorAttachment
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
				.imageView = swapChain.imageViews[imageIndex],
				.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
				.storeOp = VK_ATTACHMENT_STORE_OP_STORE
			};

			VkRenderingInfo uiRenderingInfo
			{
				.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
				.renderArea = { 0, 0, width, height },
				.layerCount = 1,
				.colorAttachmentCount = 1,
				.pColorAttachments = &uiColorAttachment
			};

			vkCmdBeginRendering(commandBuffer, &uiRenderingInfo);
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

			VkPipelineStageFlags waitStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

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
			if ((result == VK_ERROR_OUT_OF_DATE_KHR) || (result == VK_SUBOPTIMAL_KHR))
			{
				windowResize();
			}
			else if (result != VK_SUCCESS)
			{
				throw "could not present the image to the swap chain";
			}

			currentFrame = (currentFrame + 1) % MAX_CONCURRENT_FRAMES;
		}
	}



	virtual void OnUpdateUIOverlay(vkt::UIOverlay* overlay)
	{
		if(overlay->header("Settings"))
		{
			overlay->text("Input Attachments");

			overlay->comboBox("##attachment", &uboParams.attachmentIndex, { "color", "depth" });
			switch(uboParams.attachmentIndex)
			{
				case 0:
				{
					overlay->text("Brightness");
					overlay->sliderFloat("##b", &uboParams.brightnessContrast[0], 0.0f, 2.0f);
					overlay->text("Contrast");
					overlay->sliderFloat("##c", &uboParams.brightnessContrast[1], 0.0f, 4.0f);
					break;
				}
				case 1:
				{
					overlay->text("Visible range");
					overlay->sliderFloat("min", &uboParams.range[0], 0.0f, uboParams.range[1]);
					overlay->sliderFloat("max", &uboParams.range[1], uboParams.range[0], 1.0f);
					break;
				}
			}
		}
	}

public:
	
	vkglTF::Model scene;

	struct UBOMatrices
	{
		glm::mat4 projection;
		glm::mat4 model;
		glm::mat4 view;

	} uboMatrices;

	struct UBOParams
	{
		glm::vec2 brightnessContrast{ 0.5f, 1.8f };
		glm::vec2 range{ 0.6f, 1.0f };
		int32_t attachmentIndex = 0;
	} uboParams;

	struct UniformBuffers
	{
		struct : VulkanBuffer
		{
			uint8_t* mapped{ nullptr };
		} matrices, params;

		VkDescriptorSet attachmentWriteDescriptorSet{ VK_NULL_HANDLE };
		VkDescriptorSet attachmentReadDescriptorSet{ VK_NULL_HANDLE };
	};
	std::array<UniformBuffers, MAX_CONCURRENT_FRAMES> uniformBuffers;

	struct 
	{
		VkPipelineLayout attachmentWrite{ VK_NULL_HANDLE };
		VkPipelineLayout attachmentRead{ VK_NULL_HANDLE };
	} pipelineLayouts;

	struct 
	{
		VkPipeline attachmentWrite{ VK_NULL_HANDLE };
		VkPipeline attachmentRead{ VK_NULL_HANDLE };
	} pipelines;

	struct 
	{
		VkDescriptorSetLayout attachmentWrite{ VK_NULL_HANDLE };
		VkDescriptorSetLayout attachmentRead{ VK_NULL_HANDLE };
	} descriptorSetLayouts;

	struct Attachments
	{
		FrameBufferAttachment color, depth;
	} attachments;

	VkExtent2D attachmentSize;

	const VkFormat colorFormat = VK_FORMAT_R8G8B8A8_UNORM;

	PFN_vkCmdSetRenderingAttachmentLocationsKHR vkCmdSetRenderingAttachmentLocationsKHR{ nullptr };
	PFN_vkCmdSetRenderingInputAttachmentIndicesKHR vkCmdSetRenderingInputAttachmentIndicesKHR{ nullptr };

};

VULKAN_EXAMPLE_MAIN()