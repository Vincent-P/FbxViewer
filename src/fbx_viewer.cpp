#include "fbx_viewer.h"

#include <imgui.h>
#include <implot.h>
#include <cstdlib> 
#include <ufbx.h>
#include <cstdio>
#include <windows.h>

bool platform_file_dialog(char* out_name_buffer, size_t out_name_buffer_size)
{
	OPENFILENAMEA ofn;       // common dialog box structure
	// Initialize OPENFILENAME
	ZeroMemory(&ofn, sizeof(ofn));
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = NULL;
	ofn.lpstrFile = out_name_buffer;
	ofn.nMaxFile = (DWORD)out_name_buffer_size;
	ofn.lpstrFilter = "All\0*.*\0Text\0*.TXT\0";
	ofn.nFilterIndex = 1;
	ofn.lpstrFileTitle = NULL;
	ofn.nMaxFileTitle = 0;
	ofn.lpstrInitialDir = NULL;
	ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
	return GetOpenFileNameA(&ofn) == TRUE;
}



struct FbxViewer
{
	char temp_memory[2 * 1024 * 1024];
	size_t temp_memory_cursor;

	char filename[512];
	char zero;
	ufbx_error last_error;
	ufbx_load_opts load_opts;
	ufbx_scene* scene;
};

FbxViewer* fbx_viewer_init()
{
	FbxViewer* viewer = (FbxViewer*)calloc(1, sizeof(FbxViewer));

	    viewer->load_opts.target_axes.right = UFBX_COORDINATE_AXIS_POSITIVE_X;
        viewer->load_opts.target_axes.up = UFBX_COORDINATE_AXIS_POSITIVE_Z;
        viewer->load_opts.target_axes.front = UFBX_COORDINATE_AXIS_NEGATIVE_Y;
        viewer->load_opts.target_unit_meters = 1.0f;

	return viewer;
}

template<typename T>
T* fbx_viewer_temp_alloc(FbxViewer* viewer, size_t count = 1)
{
	size_t size = sizeof(T) * count;
	assert(viewer->temp_memory_cursor + size < sizeof(viewer->temp_memory));

	T* ptr = (T*)(viewer->temp_memory + viewer->temp_memory_cursor);
	viewer->temp_memory_cursor += size;
	return ptr;
}

const char* fbx_viewer_temp_format(FbxViewer* viewer, const char* fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	char* buffer = fbx_viewer_temp_alloc<char>(viewer, 1024);
	int actual_bytes_written = vsnprintf(buffer, 1024, fmt, args);
	va_end(args);
	assert(0 <= actual_bytes_written && (size_t)actual_bytes_written < 1024);
	viewer->temp_memory_cursor = viewer->temp_memory_cursor - 1024 + (size_t)actual_bytes_written;
	return buffer;
}

const char* const space_conversion_labels[3] = { "Root transform", "Adjust transforms", "Modify geometry" };
const char* const pivot_handling_labels[3] = { "Retain (Take pivots into account)", "Adjust to pivot (Translate objects to be located at their pivot)", "Adjust to rotation pivot (Translate objects to be located at their rotation pivot)" };
const char* const mirror_axis_labels[4] = { "None", "X", "Y", "Z" };
const char* const coordinate_axis_labels[] = { "+X", "-X", "+Y", "-Y", "+Z", "Unknown", nullptr };
const char* const element_type_labels[] = {
	"ufbx_unknown",
	"ufbx_node",
	"ufbx_mesh",
	"ufbx_light",
	"ufbx_camera",
	"ufbx_bone",
	"ufbx_empty",
	"ufbx_line_curve",
	"ufbx_nurbs_curve",
	"ufbx_nurbs_surface",
	"ufbx_nurbs_trim_surface",
	"ufbx_nurbs_trim_boundary",
	"ufbx_procedural_geometry",
	"ufbx_stereo_camera",
	"ufbx_camera_switcher",
	"ufbx_marker",
	"ufbx_lod_group",
	"ufbx_skin_deformer",
	"ufbx_skin_cluster",
	"ufbx_blend_deformer",
	"ufbx_blend_channel",
	"ufbx_blend_shape",
	"ufbx_cache_deformer",
	"ufbx_cache_file",
	"ufbx_material",
	"ufbx_texture",
	"ufbx_video",
	"ufbx_shader",
	"ufbx_shader_binding",
	"ufbx_anim_stack",
	"ufbx_anim_layer",
	"ufbx_anim_value",
	"ufbx_anim_curve",
	"ufbx_display_layer",
	"ufbx_selection_set",
	"ufbx_selection_node",
	"ufbx_character",
	"ufbx_constraint",
	"ufbx_audio_layer",
	"ufbx_audio_clip",
	"ufbx_pose",
	"ufbx_metadata_object",
	"<invalid>",
};

void imgui_ufbx_load_opts(ufbx_load_opts* opts)
{
	ImGui::Combo("Space conversion", (int*)&opts->space_conversion, space_conversion_labels, 3);
	ImGui::Combo("Pivot handling", (int*)&opts->pivot_handling, pivot_handling_labels, 3);
	ImGui::Combo("Handedness conversion axis", (int*)&opts->handedness_conversion_axis, mirror_axis_labels, 4);
	ImGui::Checkbox("Handedness retain winding", (bool*)&opts->handedness_conversion_retain_winding);
	ImGui::TextUnformatted("Target axes:");
	ImGui::Indent();
	ImGui::Combo("right", (int*)&opts->target_axes.right, coordinate_axis_labels, 6);
	ImGui::Combo("up", (int*)&opts->target_axes.up, coordinate_axis_labels, 6);
	ImGui::Combo("front", (int*)&opts->target_axes.front, coordinate_axis_labels, 6);
	ImGui::Unindent();
	ImGui::InputFloat("Target unit meters", &opts->target_unit_meters);
}


void imgui_ufbx_scene_settings(ufbx_scene_settings* settings)
{

	ImGui::TextUnformatted("Axes:");
	ImGui::Indent();
	ImGui::BeginDisabled();
	ImGui::Combo("right", (int*)&settings->axes.right, coordinate_axis_labels, 6);
	ImGui::Combo("up", (int*)&settings->axes.up, coordinate_axis_labels, 6);
	ImGui::Combo("front", (int*)&settings->axes.front, coordinate_axis_labels, 6);
	ImGui::EndDisabled();
	ImGui::Unindent();
	ImGui::Text("Unit meters: %f", settings->unit_meters);
	ImGui::Text("FPS: %f", settings->frames_per_second);
	ImGui::Text("Original axis up: %s", coordinate_axis_labels[settings->original_axis_up]);
	ImGui::Text("Original unit meters: %f", settings->original_unit_meters);

}

void fbx_viewer_load_scene(FbxViewer* viewer)
{
	if (viewer->scene) {
		ufbx_free_scene(viewer->scene);
	}

	viewer->scene = ufbx_load_file(viewer->filename, &viewer->load_opts, &viewer->last_error);
}

void fbx_viewer_update_open(FbxViewer* viewer)
{
	if (platform_file_dialog(viewer->filename, sizeof(viewer->filename)))
	{
		fbx_viewer_load_scene(viewer);
	}
}

void fbx_viewer_update_reload(FbxViewer* viewer)
{
	if (viewer->filename[0])
	{
		fbx_viewer_load_scene(viewer);
	}
}

void fbx_viewer_update(FbxViewer* viewer)
{
	// Reset temp allocator
	viewer->temp_memory_cursor = 0;

	// ImGui::ShowDemoWindow();
	// ImPlot::ShowDemoWindow();

	// Fullscreen window
#ifdef IMGUI_HAS_VIEWPORT
	ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->GetWorkPos());
	ImGui::SetNextWindowSize(viewport->GetWorkSize());
	ImGui::SetNextWindowViewport(viewport->ID);
#else 
	ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
	ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
#endif
	ImGui::Begin("Main", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_MenuBar);
	if (ImGui::BeginMenuBar())
	{
		if (ImGui::BeginMenu("Menu"))
		{
			if (ImGui::MenuItem("Open", "Ctrl+O"))
			{
				fbx_viewer_update_open(viewer);
			}
			if (ImGui::MenuItem("Reload", "F5"))
			{
				fbx_viewer_update_reload(viewer);
			}
			if (ImGui::BeginMenu("Open Recent"))
			{
				ImGui::MenuItem("fish_hat.c");
				ImGui::MenuItem("fish_hat.inl");
				ImGui::MenuItem("fish_hat.h");
				if (ImGui::BeginMenu("More.."))
				{
					ImGui::MenuItem("Hello");
					ImGui::MenuItem("Sailor");
					ImGui::EndMenu();
				}
				ImGui::EndMenu();
			}
			ImGui::EndMenu();
		}
		ImGui::EndMenuBar();
	}
	if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O))
	{
		fbx_viewer_update_open(viewer);
	}
	if (ImGui::Shortcut(ImGuiKey_F5))
	{
		fbx_viewer_update_reload(viewer);
	}

	ImGuiIO& io = ImGui::GetIO(); (void)io;
	ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate);

	ImGui::Text("File: %s", viewer->filename);
	if (viewer->last_error.type != UFBX_ERROR_NONE)
	{
		ImGui::TextUnformatted(viewer->last_error.description.data);
	}


	ImGui::PushID("Load options");
	if (ImGui::CollapsingHeader("Load options")) {
		imgui_ufbx_load_opts(&viewer->load_opts);
	}
	ImGui::PopID();


	if (viewer->scene) {
		ImGui::PushID("Scene Settings");
		if (ImGui::CollapsingHeader("Scene Settings")) {
			imgui_ufbx_scene_settings(&viewer->scene->settings);
		}
		ImGui::PopID();


		ImGui::PushID("Nodes");
		if (ImGui::CollapsingHeader("Nodes") && viewer->scene->root_node) {

			auto display_node = [](ufbx_node* node, int depth, auto& display_node_ref) -> void {
				ImGui::PushID((int)node->element_id);
				ImGui::Indent(depth * 20.0f);
				ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DrawLinesToNodes;
				if (node->children.count == 0) flags |= ImGuiTreeNodeFlags_Leaf;
				if (ImGui::TreeNodeEx((const void*)node->element_id, flags, "%s (Type: %s)", node->name.data, element_type_labels[node->element.type])) {

					// display node local transform matrix
					ImGui::TextUnformatted("Local Transform:");
					ImGui::Text("Local Translation: % .3f % .3f % .3f", node->local_transform.translation.x, node->local_transform.translation.y, node->local_transform.translation.z);
					ImGui::Text("Local Rotation: % .3f % .3f % .3f % .3f", node->local_transform.rotation.x, node->local_transform.rotation.y, node->local_transform.rotation.z, node->local_transform.rotation.w);
					ImGui::Text("Local Scale: % .3f % .3f % .3f", node->local_transform.scale.x, node->local_transform.scale.y, node->local_transform.scale.z);

					if (node->children.count > 0)
					{
						ImGui::Text("Children:");
						for (uint32_t ichild = 0; ichild < node->children.count; ichild++) {
							display_node_ref(node->children[ichild], depth + 1, display_node_ref);
						}
					}
					ImGui::TreePop();
				}
				ImGui::Unindent(depth * 20.0f);
				ImGui::PopID();
				};

			display_node(viewer->scene->root_node, 0, display_node);
		}
		ImGui::PopID();


		ImGui::PushID("Animations");
		if (ImGui::CollapsingHeader("Animations") && viewer->scene->root_node) {

			static int i_selected_stack = 0;
			static int i_anim_prop = 0;

			if (ImGui::BeginCombo("Animation Stack", viewer->scene->anim_stacks.data[i_selected_stack]->name.data))
			{
				for (uint32_t istack = 0; istack < viewer->scene->anim_stacks.count; istack++) {
					ufbx_anim_stack* anim_stack = viewer->scene->anim_stacks.data[istack];
					if (ImGui::Selectable(anim_stack->name.data))
					{
						i_selected_stack = istack;

						if (i_anim_prop >= anim_stack->layers[0]->anim_props.count) {
							i_anim_prop = 0;
						}
					}
				}
				ImGui::EndCombo();
			}

			ufbx_anim_stack* anim_stack = viewer->scene->anim_stacks.data[i_selected_stack];
			ufbx_anim_layer* anim_layer = anim_stack->layers[0];

			double time_begin = anim_stack->time_begin;
			double time_end = anim_stack->time_end;

			ImGui::SliderInt("Values", &i_anim_prop, 0, (int)(anim_layer->anim_props.count - 1));
			ufbx_anim_prop anim_prop = anim_layer->anim_props.data[i_anim_prop];
			ufbx_element* animated_element = anim_prop.element;
			ufbx_anim_value* anim_value = anim_prop.anim_value;


			char const* plot_title = fbx_viewer_temp_format(viewer, "Animation Curve: %s - %s", animated_element->name.data, anim_prop.prop_name.data);
			if (ImPlot::BeginPlot(plot_title))
			{
				int capacity = 128;

				if (anim_value->curves[0])
				{
					float* X_values = fbx_viewer_temp_alloc<float>(viewer, capacity);
					float* X_times = fbx_viewer_temp_alloc<float>(viewer, capacity);
					size_t length = anim_value->curves[0]->keyframes.count > capacity ? capacity : anim_value->curves[0]->keyframes.count;
					for (uint32_t ikey = 0; ikey < length; ikey++) {
						ufbx_keyframe keyframe = anim_value->curves[0]->keyframes.data[ikey];
						X_times[ikey] = (float)keyframe.time;
						X_values[ikey] = (float)keyframe.value;
					}

					ImPlot::SetNextMarkerStyle(ImPlotMarker_Diamond, 6, ImPlot::GetColormapColor(3), IMPLOT_AUTO, ImPlot::GetColormapColor(3));
					ImPlot::PlotScatter("X", X_times, X_values, (int)length);
				}
				else
				{
					ImPlot::PlotInfLines("X", &anim_value->default_value.x, 1);
				}

				if (anim_value->curves[1])
				{
					float* Y_values = fbx_viewer_temp_alloc<float>(viewer, capacity);
					float* Y_times = fbx_viewer_temp_alloc<float>(viewer, capacity);
					size_t length = anim_value->curves[1]->keyframes.count > capacity ? capacity : anim_value->curves[1]->keyframes.count;
					for (uint32_t ikey = 0; ikey < length; ikey++) {
						ufbx_keyframe keyframe = anim_value->curves[1]->keyframes.data[ikey];
						Y_times[ikey] = (float)keyframe.time;
						Y_values[ikey] = (float)keyframe.value;
					}
					ImPlot::SetNextMarkerStyle(ImPlotMarker_Diamond, 6, ImPlot::GetColormapColor(2), IMPLOT_AUTO, ImPlot::GetColormapColor(2));
					ImPlot::PlotScatter("Y", Y_times, Y_values, (int)length);
				}
				else
				{
					ImPlot::PlotInfLines("Y", &anim_value->default_value.y, 1);
				}

				if (anim_value->curves[2])
				{
					float* Z_values = fbx_viewer_temp_alloc<float>(viewer, capacity);
					float* Z_times = fbx_viewer_temp_alloc<float>(viewer, capacity);
					size_t length = anim_value->curves[2]->keyframes.count > capacity ? capacity : anim_value->curves[2]->keyframes.count;
					for (uint32_t ikey = 0; ikey < length; ikey++) {
						ufbx_keyframe keyframe = anim_value->curves[2]->keyframes.data[ikey];
						Z_times[ikey] = (float)keyframe.time;
						Z_values[ikey] = (float)keyframe.value;
					}
					ImPlot::SetNextMarkerStyle(ImPlotMarker_Diamond, 6, ImPlot::GetColormapColor(0), IMPLOT_AUTO, ImPlot::GetColormapColor(0));
					ImPlot::PlotScatter("Z", Z_times, Z_values, (int)length);
				}
				else
				{
					ImPlot::PlotInfLines("Y", &anim_value->default_value.z, 1);
				}

				ImPlot::EndPlot();
			}

			static int i_selected_node = 0;
			static float time = 0.0f;
			ImGui::PushID("anim_nodes");
			if (ImGui::BeginCombo("Node", viewer->scene->nodes[0]->name.data))
			{
				for (uint32_t inode = 0; inode < viewer->scene->nodes.count; inode++) {
					ufbx_node* node = viewer->scene->nodes.data[inode];
					if (ImGui::Selectable(fbx_viewer_temp_format(viewer, "%s##%u", node->name.data, inode)))
					{
						i_selected_node = inode;
					}
				}
				ImGui::EndCombo();
			}
			ImGui::PopID();

			ImGui::SliderFloat("Time", &time, (float)time_begin, (float)time_end);
			ufbx_transform transform = ufbx_evaluate_transform(anim_stack->anim, viewer->scene->nodes.data[i_selected_node], time);
			ImGui::Text("Node Translation: % .3f % .3f % .3f", transform.translation.x, transform.translation.y, transform.translation.z);
			ImGui::Text("Node Rotation: % .3f % .3f % .3f % .3f", transform.rotation.x, transform.rotation.y, transform.rotation.z, transform.rotation.w);
			ImGui::Text("Node Scale: % .3f % .3f % .3f", transform.scale.x, transform.scale.y, transform.scale.z);
		}
		ImGui::PopID();
	}

	ImGui::End();
}
