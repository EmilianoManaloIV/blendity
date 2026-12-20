# Drawing in Blendity

Open **Window > Draw** to sketch beside your project. For a larger pad with the full layer stack, choose **Window > Layouts > Drawing**. Drawing with References also opens the Board. Switch to Scene to model with your normal tools.

1. Choose **Canvas**. Scene Camera and Game Camera share the scene sketch. Paper has its own file and Undo history. Use **More > Paper** to make or open a sheet.
2. Choose **Brush** and select a preset. Hold B and drag horizontally to adjust size or vertically for opacity. Use **Steady** to smooth hand motion and **Predictive Stroke** for correction on release. Choose Freehand to keep the line as drawn.
3. Use **Erase** (E) to cut strokes on visible, unlocked layers. **Ink** (B) restores your last drawing brush and leaves shape or selection tools. Shortcuts apply over the pad and can be rebound.
4. Use **Layers > New Layer** or select a numbered layer. **Open Layers Panel** gives you masks, locks, opacity, blend modes and reordering.
5. Zoom with the wheel, pan with Space and drag, fit with Home and hide the toolbar with Tab. Esc brings hidden tools back. It can also cancel a transform or finish a Pen path.

In a narrow dock, use **More** for Ink, Erase, Source and Layers. More also holds Pen settings, Guides, Select, Shapes and the Build commands. Turn off **Place in 3D** to keep new camera strokes flat. Mesh > Draw still constructs mesh shapes.

For scripts, use `window Draw`, `draw source scene|game|paper`, `sketch brush Eraser`, `sketch brush last` and `sketch layer add`. The legacy `sketch on` explicitly enables Scene and Game overlay input on a camera source. Use `sketch off` to stop it, then Ink in Draw to resume there.
