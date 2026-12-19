// SPDX-License-Identifier: MIT OR Apache-2.0
// The person's culture, as the system's own ICU says it: names, patterns in
// CLDR's letters, and phrases of time. Where there is no ICU it is English as
// the United States writes it. Not for two threads at once.
namespace Fluxion.Platform;

public enum Width { Wide, Abbreviated, Narrow }
/// <summary>A name inside a date ("września"), or on its own ("wrzesień").</summary>
public enum NameContext { InFormat, Standalone }
public enum Style { Full, Long, Medium, Short }
public enum TimeUnit { Seconds, Minutes, Hours, Days, Weeks, Months, Quarters, Years }
/// <summary>Which form a noun takes after a number.</summary>
public enum Plural { Zero, One, Two, Few, Many, Other }

public sealed unsafe class Culture : IDisposable
{
    private void* handle;

    private Culture(void* handle) => this.handle = handle;

    /// <summary>A BCP 47 tag, "hu-HU"; null: the person's own. The fallback where the system has no ICU.</summary>
    public static Culture Open(string? tag = null)
    {
        using var strings = new Utf8Arena();
        void* c = Native.fx_platform_culture_open(strings.Add(tag));
        return c != null ? new Culture(c) : throw new OutOfMemoryException();
    }

    /// <summary>English as the United States writes it, whatever the system has.</summary>
    public static Culture OpenEnglish()
    {
        void* c = Native.fx_platform_culture_open_english();
        return c != null ? new Culture(c) : throw new OutOfMemoryException();
    }

    public void Dispose()
    {
        if (handle != null) Native.fx_platform_culture_close(handle);
        handle = null;
    }

    private void* Live => handle != null ? handle : throw new ObjectDisposedException(nameof(Culture));

    /// <summary>The person's locale, as a BCP 47 tag.</summary>
    public static string UserLocale
    {
        get
        {
            byte* tag = stackalloc byte[64];
            return Native.Text(tag, (int)Native.fx_platform_user_locale(tag));
        }
    }

    /// <summary>How far the system's time zone is from UTC at that moment.</summary>
    public static TimeSpan UtcOffset(DateTimeOffset at) => TimeSpan.FromSeconds(Native.fx_platform_utc_offset(at.ToUnixTimeMilliseconds()));

    /// <summary>The system's time zone: "Europe/Budapest".</summary>
    public static string TimeZoneName => Native.Written((p, cap) => Native.fx_platform_time_zone_name(p, cap));

    public string Tag => Native.Text(Native.fx_platform_culture_tag(Live));
    /// <summary>False: the fallback.</summary>
    public bool FromSystem => Native.fx_platform_culture_from_system(Live);

    /// <summary>1 to 12.</summary>
    public string Month(int month, Width width = Width.Wide, NameContext context = NameContext.InFormat) =>
        Native.Text(Native.fx_platform_culture_month(Live, (uint)month, width, context));
    /// <summary>Monday 1 to Sunday 7.</summary>
    public string Weekday(DayOfWeek day, Width width = Width.Wide, NameContext context = NameContext.InFormat) =>
        Native.Text(Native.fx_platform_culture_weekday(Live, day == DayOfWeek.Sunday ? 7u : (uint)day, width, context));
    /// <summary>0: before noon, 1: after.</summary>
    public string DayPeriod(int which) => Native.Text(Native.fx_platform_culture_day_period(Live, (uint)which));
    /// <summary>0: before the common era, 1: in it.</summary>
    public string Era(int which, Width width = Width.Abbreviated) => Native.Text(Native.fx_platform_culture_era(Live, (uint)which, width));
    /// <summary>1 to 4.</summary>
    public string Quarter(int quarter, Width width = Width.Wide) => Native.Text(Native.fx_platform_culture_quarter(Live, (uint)quarter, width));

    public string DatePattern(Style style) => Native.Text(Native.fx_platform_culture_date_pattern(Live, style));
    public string TimePattern(Style style) => Native.Text(Native.fx_platform_culture_time_pattern(Live, style));
    public string DateTimePattern(Style date, Style time) => Native.Text(Native.fx_platform_culture_date_time_pattern(Live, date, time));

    public DayOfWeek FirstWeekday => (DayOfWeek)(Native.fx_platform_culture_first_weekday(Live) % 7);
    /// <summary>Days of the year's first week that must be in it.</summary>
    public int MinimalDays => (int)Native.fx_platform_culture_minimal_days(Live);
    public bool TwelveHours => Native.fx_platform_culture_twelve_hours(Live);

    /// <summary>The culture's pattern for a skeleton: "MMMMd" is "MMMM d." in Hungarian.</summary>
    public string BestPattern(string skeleton)
    {
        using var strings = new Utf8Arena();
        byte* s = strings.Add(skeleton);
        void* c = Live;
        return Native.Written((p, cap) => Native.fx_platform_culture_best_pattern(c, s, p, cap));
    }

    /// <summary>How long ago or from now: -1 days is "yesterday"; numeric, "1 day ago".</summary>
    public string Relative(double value, TimeUnit unit, Width width = Width.Wide, bool numeric = false)
    {
        void* c = Live;
        return Native.Written((p, cap) => Native.fx_platform_culture_relative(c, value, unit, width, numeric, p, cap));
    }

    public Plural PluralOf(double n) => Native.fx_platform_culture_plural(Live, n);

    /// <summary>A value with its unit's name: "5 hours", "5 hr".</summary>
    public string Amount(double value, TimeUnit unit, Width width = Width.Wide)
    {
        void* c = Live;
        return Native.Written((p, cap) => Native.fx_platform_culture_amount(c, value, unit, width, p, cap));
    }

    /// <summary>Items one after another as the culture lists them: "1 hour, 5 minutes".</summary>
    public string List(Width width, params string[] items)
    {
        using var strings = new Utf8Arena();
        byte** all = strings.AddAll(items);
        void* c = Live;
        return Native.Written((p, cap) => Native.fx_platform_culture_list(c, all, (nuint)items.Length, width, p, cap));
    }

    /// <summary>The system time zone's name at that moment: "Central European Summer Time", short "CEST". Empty for the fallback.</summary>
    public string ZoneName(DateTimeOffset at, bool longName = true)
    {
        void* c = Live;
        long ms = at.ToUnixTimeMilliseconds();
        return Native.Written((p, cap) => Native.fx_platform_culture_zone_name(c, ms, longName, p, cap));
    }
}
