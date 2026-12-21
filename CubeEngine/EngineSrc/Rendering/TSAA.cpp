#include "TSAA.h"
#include <algorithm>

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "BackEnd/DeviceDescriptor.h"
#include "BackEnd/DeviceMaterial.h"
#include "BackEnd/DevicePipeline.h"
#include "RenderGraph.h"
#include "Technique/MaterialPool.h"
#include "Engine/Engine.h"
#include "Base/Camera.h"
#include "RenderViewData.h"
#include "BackEnd/DeviceFrameBuffer.h"
namespace tzw
{
	Matrix44 TSAA::buildHistoryClipTransform(Matrix44 historyProjection, Matrix44 historyCameraTransform,
		Matrix44 projection, Matrix44 cameraTransform)
	{
		const glm::dmat4 previousCamera(glm::make_mat4(historyCameraTransform.data()));
		const glm::dmat4 currentCamera(glm::make_mat4(cameraTransform.data()));
		const glm::dmat4 previousProjection(glm::make_mat4(historyProjection.data()));
		const glm::dmat4 currentProjection(glm::make_mat4(projection.data()));
		// Cancel world translation in double precision before uploading the clip-space transform.
		const glm::dmat4 currentToPreviousView = glm::inverse(previousCamera) * currentCamera;
		const glm::dmat4 clipToHistory = previousProjection * currentToPreviousView * glm::inverse(currentProjection);
		Matrix44 result;
		for(int column = 0; column < 4; ++column)
		{
			for(int row = 0; row < 4; ++row)
			{
				result.data()[column * 4 + row] = static_cast<float>(clipToHistory[column][row]);
			}
		}
		return result;
	}

	void TSAA::init()
	{
		if(!m_material)
		{
			m_material = new MaterialInstance();
			m_material->loadFromMaterial("TSAA");
			MaterialPool::shared()->addMaterial("TSAA", m_material);
		}
		m_attachments = {
			{ImageFormat::RGBA16_Float, false},
			{ImageFormat::D24_UNorm_S8_UInt, true}
		};
        m_offset = vec2(0, 0);
		m_index = 0;
		m_targetBufferIndex = 0;
		resetHistory();
	}
    float TemporalHalton(int Index, int Base) noexcept
	{
		float Result   = 0.0f;
		float InvBase  = 1.0f / static_cast<float>(Base);
		float Fraction = InvBase;
		while (Index > 0)
		{
			Result += (Index % Base) * Fraction;
			Index /= Base;
			Fraction *= InvBase;
		}
		return Result;
	}
    void TSAA::preTick(Camera* camera)
    {
        if(!camera || m_framePending || camera != m_historyCamera)
        {
            resetHistory();
        }
        if(!camera) return;
        m_framePending = true;
        m_index = (m_index + 1) % 16;
        // Generate current-frame jitter in pixels and apply it for scene rendering.
        m_offset = vec2((TemporalHalton(m_index + 1, 2) - 0.5f) * m_jitterScalePixels, (TemporalHalton(m_index + 1, 3) - 0.5f) * m_jitterScalePixels);
        camera->setOffsetPixel(m_offset.x, m_offset.y);
    }
	void TSAA::resetHistory()
	{
		m_hasHistory = false;
		m_framePending = false;
		m_historyCamera = nullptr;
	}
	MaterialInstance* TSAA::material() const
	{
		return m_material;
	}

	const DeviceAttachmentInfoList& TSAA::attachments() const
	{
		return m_attachments;
	}

	int TSAA::targetBufferIndex() const
	{
		return m_targetBufferIndex;
	}

	int TSAA::historyBufferIndex() const
	{
		return 1 - m_targetBufferIndex;
	}

    void TSAA::executeResolve(RenderGraphPassContext& graphContext, DeviceTexture * historyFrame, DeviceTexture * historyDepth, DeviceTexture * currFrame, DeviceTexture * depth)
    {
        auto camera = graphContext.camera();
        const RenderViewData* view = graphContext.viewData();
        if (!camera || !view) return;
		auto pipeline = graphContext.pipeline();
		auto descriptor = graphContext.materialDescriptor();
		if(!pipeline || !descriptor || !historyFrame || !historyDepth || !currFrame || !depth || !graphContext.targetFrameBuffer())
		{
			return;
		}
        vec2 winSize = graphContext.targetFrameBuffer()->getSize();
        // History uses the unjittered projection without mutating the game camera.
        Matrix44 projection = view->projection;
        projection.data()[8] = projection.data()[9] = 0;
        Matrix44 cameraTransform = view->cameraTransform;
        bool useHistory = m_hasHistory && camera == m_historyCamera
            && winSize.x == m_historySize.x && winSize.y == m_historySize.y;
        bool stationary = useHistory && std::equal(projection.data(), projection.data() + 16, m_historyProjection.data())
            && std::equal(cameraTransform.data(), cameraTransform.data() + 16, m_historyCameraTransform.data());
        Matrix44 clipToHistory;
        if(useHistory && !stationary)
        {
            clipToHistory = buildHistoryClipTransform(m_historyProjection, m_historyCameraTransform, projection, cameraTransform);
        }
        vec2 historyClipPlanes = useHistory ? m_historyClipPlanes : vec2(view->cameraInfo.x, view->cameraInfo.y);
        vec2 jitterUV = vec2(m_offset.x / winSize.x, m_offset.y / winSize.y);
        pipeline->getShadingParams()->setVar("TU_jitterUV", jitterUV);
        pipeline->getShadingParams()->setVar("TU_ClipToHistory", clipToHistory);
        pipeline->getShadingParams()->setVar("TU_HistoryInfo", vec4(historyClipPlanes.x, historyClipPlanes.y, useHistory ? 1.0f : 0.0f, stationary ? 1.0f : 0.0f));
        pipeline->getShadingParams()->setVar("TU_TSAAResolveParams", m_resolveParams);
        pipeline->getShadingParams()->setVar("TU_TSAARejectionParams", m_rejectionParams);
        pipeline->getShadingParams()->setVar("TU_TSAADebugMode", m_debugMode);

        graphContext.material()->updateUniform();
        descriptor->updateDescriptorByBinding(1, historyFrame);
        descriptor->updateDescriptorByBinding(2, currFrame);
        // Depth is the GBuffer depth supplied by GraphicsRenderer, not the deferred lighting/fog depth.
        descriptor->updateDescriptorByBinding(3, depth);
        descriptor->updateDescriptorByBinding(4, historyDepth);
        graphContext.bindSinglePipelineDescriptor();
        graphContext.drawScreenQuad();
		m_historyProjection = projection;
		m_historyCameraTransform = cameraTransform;
		m_historyCamera = camera;
		m_historySize = winSize;
		m_historyClipPlanes = vec2(view->cameraInfo.x, view->cameraInfo.y);
		m_hasHistory = true;
		m_framePending = false;
		m_targetBufferIndex = 1 - m_targetBufferIndex;
    }
}
