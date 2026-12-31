package dev.gl.browser;

import android.app.Activity;
import android.app.Dialog;
import android.graphics.Typeface;
import android.view.Gravity;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/** Android handles Back, text selection and scrolling independently of the page. */
final class ReaderDialog {
    private ReaderDialog() {}

    static void show(Activity ctx, String title, String body) {
        Dialog dialog = new Dialog(ctx, android.R.style.Theme_Material_NoActionBar);
        LinearLayout root = new LinearLayout(ctx);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(0xFF141418);
        int padding = ThemePalette.dp(ctx, 22);
        TextView close = new TextView(ctx);
        close.setText("Cerrar lectura");
        close.setTextSize(16);
        close.setTextColor(0xFFD3C7FF);
        close.setGravity(Gravity.CENTER_VERTICAL | Gravity.END);
        close.setPadding(padding, 0, padding, 0);
        close.setOnClickListener(v -> dialog.dismiss());
        root.addView(close, LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 52));
        ScrollView scroll = new ScrollView(ctx);
        LinearLayout article = new LinearLayout(ctx);
        article.setOrientation(LinearLayout.VERTICAL);
        article.setPadding(padding, padding, padding, padding * 2);
        TextView heading = new TextView(ctx);
        heading.setText(title);
        heading.setTextSize(26);
        heading.setTypeface(Typeface.DEFAULT_BOLD);
        heading.setTextColor(0xFFF4F4F7);
        heading.setPadding(0, 0, 0, padding);
        article.addView(heading);
        TextView text = new TextView(ctx);
        text.setText(body);
        text.setTextIsSelectable(true);
        text.setTextSize(19);
        text.setTypeface(Typeface.SERIF);
        text.setLineSpacing(0, 1.45f);
        text.setTextColor(0xFFE0E0E6);
        article.addView(text);
        scroll.addView(article);
        root.addView(scroll);
        dialog.setContentView(root);
        dialog.show();
    }
}
