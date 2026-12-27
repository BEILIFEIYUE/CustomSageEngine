// RA3TerrainRenderOld.inl: the scorch marks before 5DE5D0 and 5C1C50 were read (GGC_RA3_SCORCH_MARKS_OLD=1). Included by RA3TerrainRender.cpp

void scorchGridsOld(const RA3Render::View &view, std::vector<ScorchVertex> &vertices, std::vector<uint32_t> &indices)
{
	auto pack = [](float v) { const float b = (v + 1.0f) * 100.0f; return (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b + 0.5f); };
	for (const Scorch &s : g.scorches)
	{
		// (seen: its square against the view's frustum, roughly by its centre and radius)
		const float c[4] = {s.x, s.y, TheTerrainLogic->getGroundHeight(s.x, s.y), 1};
		float clip[4] = {0, 0, 0, 0};
		for (int j = 0; j < 4; ++j)
			for (int i = 0; i < 4; ++i)
				clip[j] += c[i] * view.viewProj.m[i][j];
		if (clip[3] <= 0)
			continue;
		const float margin = s.radius * 2 * fabsf(view.viewProj.m[0][0]) + 0.2f * clip[3];
		if (clip[0] < -clip[3] - margin || clip[0] > clip[3] + margin || clip[1] < -clip[3] - margin || clip[1] > clip[3] + margin)
			continue;
		const int n = lesser(8, greater(2, (int)ceilf(2 * s.radius / 10.0f)));
		const int tile = s.type - 1;
		const float u0 = (float)(tile % 4) / 4.0f, v0 = (float)(tile / 4) / 4.0f;
		const uint32_t first = (uint32_t)vertices.size();
		const float turnC = cosf(s.turn), turnS = sinf(s.turn);
		for (int j = 0; j <= n; ++j)
			for (int i = 0; i <= n; ++i)
			{
				const float fu = (float)i / n, fv = (float)j / n;
				const float ox = 2 * s.radius * fu - s.radius, oy = 2 * s.radius * fv - s.radius;
				const float x = s.x + ox * turnC - oy * turnS, y = s.y + ox * turnS + oy * turnC;
				Coord3D nrm;
				nrm.set(0, 0, 1);
				const float z = TheTerrainLogic->getGroundHeight(x, y, &nrm);
				ScorchVertex v;
				v.position[0] = x;
				v.position[1] = y;
				v.position[2] = z + 0.1f;
				v.position[3] = 1;
				v.normal[0] = pack(nrm.x);
				v.normal[1] = pack(nrm.y);
				v.normal[2] = pack(nrm.z);
				v.normal[3] = 0;
				v.color[0] = v.color[1] = v.color[2] = v.color[3] = 255;
				// (V down the texture: north is up in the picture, then turned)
				v.uv[0] = (u0 + fu * 0.25f) * UV_SCALE;
				v.uv[1] = (v0 + (1 - fv) * 0.25f) * UV_SCALE;
				v.tangent[0] = pack(turnC);
				v.tangent[1] = pack(turnS);
				v.tangent[2] = pack(0);
				v.tangent[3] = 0;
				v.binormal[0] = pack(-turnS);
				v.binormal[1] = pack(turnC);
				v.binormal[2] = pack(0);
				v.binormal[3] = 0;
				vertices.push_back(v);
			}
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
			{
				const uint32_t a = first + j * (n + 1) + i, b = a + 1, d = a + (n + 1), e = d + 1;
				const uint32_t quad[6] = {a, b, e, a, e, d};
				for (uint32_t k : quad)
					indices.push_back(k);
			}
	}
}
