package dev.lumen.mobile;

import android.content.Context;
import android.graphics.drawable.GradientDrawable;
import android.text.Editable;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * Floating dark capsule Find-on-Page bar with match count, prev/next buttons, and close.
 */
public final class FindBarView extends LinearLayout {
    public interface Listener {
        void onQueryChanged(String query);
        void onNext();
        void onPrev();
        void onClose();
    }

    private final EditText input;
    private final TextView counter;
    private Listener listener;

    public FindBarView(Context ctx) {
        super(ctx);
        setOrientation(HORIZONTAL);
        setGravity(Gravity.CENTER_VERTICAL);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(0xF21B1B1F);
        bg.setCornerRadius(ThemePalette.dpf(ctx, 24));
        bg.setStroke(Math.max(1, ThemePalette.dp(ctx, 1)), 0x24FFFFFF);
        setBackground(bg);
        setElevation(ThemePalette.dpf(ctx, 10));
        setPadding(ThemePalette.dp(ctx, 14), 0, ThemePalette.dp(ctx, 8), 0);
        setVisibility(GONE);

        input = new EditText(ctx);
        input.setHint("Find on page...");
        input.setHintTextColor(ThemePalette.SHEET_TEXT_MUTED);
        input.setTextColor(ThemePalette.SHEET_TEXT);
        input.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        input.setBackground(null);
        input.setSingleLine(true);
        input.setImeOptions(EditorInfo.IME_ACTION_SEARCH);
        input.setOnEditorActionListener((v, id, ev) -> {
            if (listener != null) listener.onNext();
            return true;
        });
        input.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable s) {
                if (listener != null) listener.onQueryChanged(s.toString());
            }
        });
        addView(input, new LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f));

        counter = new TextView(ctx);
        counter.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        counter.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f);
        counter.setPadding(ThemePalette.dp(ctx, 6), 0, ThemePalette.dp(ctx, 6), 0);
        addView(counter);

        addView(makeBtn(ctx, Icons.Kind.CHEVRON_UP, () -> { if (listener != null) listener.onPrev(); }));
        addView(makeBtn(ctx, Icons.Kind.CHEVRON_DOWN, () -> { if (listener != null) listener.onNext(); }));
        addView(makeBtn(ctx, Icons.Kind.CLOSE, () -> {
            hide();
            if (listener != null) listener.onClose();
        }));
    }

    private View makeBtn(Context ctx, Icons.Kind kind, Runnable action) {
        Icons.IconView v = new Icons.IconView(ctx, kind, ThemePalette.SHEET_TEXT, 1.8f);
        int sz = ThemePalette.dp(ctx, 34);
        v.setLayoutParams(new LayoutParams(sz, sz));
        v.setClickable(true);
        SpringPhysics.attachPressScale(v, 0.88f);
        v.setOnClickListener(view -> action.run());
        return v;
    }

    public void setListener(Listener listener) {
        this.listener = listener;
    }

    public void setMatches(int activeOrdinal, int total) {
        if (input.getText().length() == 0) {
            counter.setText("");
        } else if (total == 0) {
            counter.setText("0/0");
        } else {
            counter.setText((activeOrdinal + 1) + "/" + total);
        }
    }

    public void show() {
        setVisibility(VISIBLE);
        setAlpha(0f);
        setTranslationY(ThemePalette.dpf(getContext(), 20));
        animate().alpha(1f).translationY(0f).setDuration(180).start();
        input.requestFocus();
        InputMethodManager imm = (InputMethodManager) getContext().getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null) imm.showSoftInput(input, InputMethodManager.SHOW_IMPLICIT);
    }

    public void hide() {
        InputMethodManager imm = (InputMethodManager) getContext().getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null) imm.hideSoftInputFromWindow(input.getWindowToken(), 0);
        input.setText("");
        counter.setText("");
        setVisibility(GONE);
    }
}
