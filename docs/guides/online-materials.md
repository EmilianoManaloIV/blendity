# Online materials

1. Open **Window > Materials > Online**. On narrow panes the search and Online controls move to a second row. Widen the pane if that row cannot fit.
2. Enter a keyword such as **wood** or **paving stones** and click **Search**. Leave it empty for popular materials. **Previous** and **Next** browse six results at a time.
3. Check the preview and package size, then click **Download**. When the import finishes, Materials selects the local asset. Downloads never change your scene automatically.
4. Select a mesh with UVs and choose **Assign to Selection** beside **Slot 0** in Materials. You can also right-click the tile and choose **Assign to Slot 0**. This changes the first slot on each selected mesh. To change another slot, drag the tile to that element in the Inspector. Drag the tile onto a face in Edit Mode for a smaller change. Undo reverses assignment. The downloaded files stay in your project.

Each ambientCG download gets a new folder under `Assets/ambientCG_<id>`. Poly Haven uses `Assets/PolyHaven_<id>`. Keep the folder together when sharing a project. It holds the ordinary `.mat`, PNG maps and `Source.txt` with the asset page, license, package link and archive SHA-256. Repeating a download uses a numbered folder. Existing imports work offline.

## Supported files

The editor reads supported public ambientCG PNG ZIPs with a Color map, plus Roughness, Metalness and NormalGL when supplied. Color uses sRGB. Data maps use Non-Color. The maps retain their stored bit depth and lose ancillary PNG metadata. AO, displacement, alternate normals, models and scripts stay out of the project. The provider's sphere preview can differ from your lighting and UVs.

An unavailable preview does not prevent a supported download. If a search fails, check internet access and the system curl executable. The editor refuses unexpected redirects, unsupported images and a redirected Assets folder. Cancel stops pending network work and attempts to remove incomplete copies. A completed save remains on disk.

## Privacy and credit

Opening Online makes no request. Search and page navigation send the query and page to the [ambientCG public API](https://docs.ambientcg.com/api/v3/assets/) and fetch thumbnail IDs from its media host. Download requests the chosen package from ambientCG and its download host. These services can see your IP address. Search terms appear in the local curl command line. Keep private information out of searches. No project files, account tokens or scene data are sent.

[ambientCG licenses the previews and files under CC0 1.0](https://docs.ambientcg.com/license/), including commercial use. Credit is optional. For example, **Wood099 from ambientCG.com, CC0 1.0 Universal**.

## Choosing a source

The provider menu changes the next search without sending a request. **Materials** returns to local assets. Searches and source checks use HTTPS on a worker. A provider limit stops the request. Wait before trying again.

- **ambientCG** has thumbnail previews and public PNG packages.
- **Poly Haven** fetches its texture catalog for local keyword filtering. **Inspect Files** asks for the selected material's file list. **Download** checks that list again and saves supported diffuse, OpenGL normal, roughness and optional metalness maps with Poly Haven credit. [Poly Haven API terms and credit](https://polyhaven.com/our-api).
- **Openverse images** sends the query to Openverse for Wikimedia Commons PNGs. **Inspect Files** asks Commons for the original file, dimensions and license. Only matching CC0 1.0 images can be saved. The image stays separate under Assets/Commons_ with its source record. No material is created. A link-only result cannot be downloaded here. Read the original page before reuse, especially for people, logos or other third-party rights. [Openverse terms](https://docs.openverse.org/terms_of_service.html) and [Commons file information](https://www.mediawiki.org/wiki/API:Imageinfo).

**Source Page** opens the named provider in your browser. The selected provider, its download host and any upstream source you check can see your IP address and requested identifiers. Poly Haven and Openverse searches can also contact thumbnail hosts. Available previews appear above the title and **Source Page**. If a preview is missing, you can still open the source or use **Inspect Files** when available. A canceled or failed search keeps your previous page.

## Resolution and memory

Use the size menu on a result to choose a native PNG offer. A single eligible size appears as a label. The material providers report a long edge such as 2048 px. The other edge can be unknown until the map is decoded. The importer never invents a square dimension or resizes a map. For a standalone Commons image, both dimensions come from the original record. Check the size tooltip for exact transfer bytes. The download button shows MiB. Each Source.txt records the saved width, height, color role and hash per map.

Only native 1K, 2K, 4K and 8K material offers qualify. Total transfer caps are 40, 96, 192 and 192 MiB respectively. Each map is limited to 10, 36, 96 or 96 MiB. Commons images can have other dimensions up to 4096 pixels per side and 10 MiB. If the transfer size is unknown, exceeds a limit or leaves too little memory, the option is unavailable. An 8K option needs several GiB of free memory and may be absent even where the provider has that size. Close memory-intensive work and search again to refresh the list. Sizes are rechecked when downloading. Existing project files are never updated automatically.
