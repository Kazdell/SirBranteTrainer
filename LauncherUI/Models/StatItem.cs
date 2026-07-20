using System.ComponentModel;
using System.Runtime.CompilerServices;

namespace LauncherUI.Models
{
    public class BindableBase : INotifyPropertyChanged
    {
        public event PropertyChangedEventHandler? PropertyChanged;
        protected void OnPropertyChanged([CallerMemberName] string? propertyName = null)
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
        }

        protected bool SetProperty<T>(ref T storage, T value, [CallerMemberName] string? propertyName = null)
        {
            if (Equals(storage, value)) return false;
            storage = value;
            OnPropertyChanged(propertyName);
            return true;
        }
    }

    public class StatItem : BindableBase
    {
        private string _valueString = "?";
        private bool _isFrozen;

        public string Id { get; set; } = string.Empty;
        public string Name { get; set; } = string.Empty;
        public bool HasFreeze { get; set; } = true;
        
        // Cheat action ID sent to IPC (e.g., "freeze_willpower")
        public string CheatId { get; set; } = string.Empty;

        public string ValueString
        {
            get => _valueString;
            set => SetProperty(ref _valueString, value);
        }

        public bool IsFrozen
        {
            get => _isFrozen;
            set => SetProperty(ref _isFrozen, value);
        }
    }

    public class StatGroup
    {
        public string Title { get; set; } = string.Empty;
        public StatItem[] Items { get; set; } = [];
    }
}
