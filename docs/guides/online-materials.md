# Online materials

1. Open **Window > Materials > Online**. On narrow panes the search and Online controls move to a second row. Widen the pane if that row cannot fit.
2. Enter a keyword such as **wood** or **paving stones** and click **Search**. Leave it empty for popular materials. **Previous** and **Next** browse six results at a time.
3. Check the preview and package size, then click **Download**. When the import finishes, Materials selects the local asset. Downloads never change your scene automatically.
4. Select a mesh with UVs and choose **Assign to Selection** beside **Slot 0** in Materials. You can also right-click the tile and choose **Assign to Slot 0**. This changes the first slot on each selected mesh. To change another slot, drag the tile to that element in the Inspector. Drag the tile onto a face in Edit Mode for a smaller change. Undo reverses assignment. The downloaded files stay in your project.

Each download gets a new folder under `Assets/ambientCG_<id>`. Keep the folder together when sharing a project. It holds the ordinary `.mat`, PNG maps and `Source.txt` with the asset page, license, package link and archive SHA-256. Repeating a download uses a numbered folder. Existing imports work offline.

## Supported files

The editor reads public 1K PNG ZIPs up to 40 MiB with a Color map, plus Roughness, Metalness and NormalGL when supplied. Color uses sRGB. Data maps use Non-Color. The maps retain their stored bit depth and lose ancillary PNG metadata. AO, displacement, alternate normals, models and scripts stay out of the project. The provider's sphere preview can differ from your lighting and UVs.

An unavailable preview does not prevent a supported download. If a search fails, check internet access and the system curl executable. The editor refuses unexpected redirects, unsupported images and a redirected Assets folder. Cancel stops pending network work. Once file creation begins it can finish.

## Privacy and credit

Opening Online makes no request. Search and page navigation send the query and page to the [ambientCG public API](https://docs.ambientcg.com/api/v3/assets/) and fetch thumbnail IDs from its media host. Download requests the chosen package from ambientCG and its download host. These services can see your IP address. Search terms appear in the local curl command line. Keep private information out of searches. No project files, account tokens or scene data are sent.

[ambientCG licenses the previews and files under CC0 1.0](https://docs.ambientcg.com/license/), including commercial use. Credit is optional. For example, **Wood099 from ambientCG.com, CC0 1.0 Universal**.
