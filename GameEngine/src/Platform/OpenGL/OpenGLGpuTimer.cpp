#include "OpenGLGpuTimer.h"

#include <glad/glad.h>

namespace GameEngine
{
	OpenGLGpuTimer::OpenGLGpuTimer()
	{
		glCreateQueries(GL_TIME_ELAPSED, QueryCount, m_Queries.data());
	}

	OpenGLGpuTimer::~OpenGLGpuTimer()
	{
		glDeleteQueries(QueryCount, m_Queries.data());
	}

	void OpenGLGpuTimer::Begin()
	{
		// All queries wait for a result, this frame is not measured
		if (m_Running || m_Pending[m_Current])
			return;

		glBeginQuery(GL_TIME_ELAPSED, m_Queries[m_Current]);
		m_Running = true;
	}

	void OpenGLGpuTimer::End()
	{
		if (!m_Running)
			return;

		glEndQuery(GL_TIME_ELAPSED);

		m_Pending[m_Current] = true;
		m_Current = (m_Current + 1) % QueryCount;
		m_Running = false;
	}

	bool OpenGLGpuTimer::GetResult(float& milliseconds)
	{
		bool found = false;

		// Read everything that is ready, oldest first, so the newest result wins
		while (m_Pending[m_Oldest])
		{
			GLint available = 0;
			glGetQueryObjectiv(m_Queries[m_Oldest], GL_QUERY_RESULT_AVAILABLE, &available);

			if (!available)
				break;

			GLuint64 nanoseconds = 0;
			glGetQueryObjectui64v(m_Queries[m_Oldest], GL_QUERY_RESULT, &nanoseconds);

			milliseconds = (float)((double)nanoseconds / 1000000.0);
			found = true;

			m_Pending[m_Oldest] = false;
			m_Oldest = (m_Oldest + 1) % QueryCount;
		}

		return found;
	}
}
