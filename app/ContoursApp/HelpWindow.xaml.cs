using System.Linq;
using System.Windows;

namespace ContoursApp;

public partial class HelpWindow : Window
{
    public HelpWindow()
    {
        InitializeComponent();
        SearchTopics();
    }

    private void SearchBox_TextChanged(object sender, System.Windows.Controls.TextChangedEventArgs e)
    {
        SearchTopics();
    }

    private void SearchTopics()
    {
        TopicsList.ItemsSource = UserGuide.Search(SearchBox?.Text ?? string.Empty, android: false).ToList();
        if (TopicsList.Items.Count > 0)
            TopicsList.SelectedIndex = 0;
        else
            BodyText.Text = "По вашему запросу ничего не найдено.";
    }

    private void TopicsList_SelectionChanged(object sender, System.Windows.Controls.SelectionChangedEventArgs e)
    {
        if (TopicsList.SelectedItem is GuideTopic topic)
            BodyText.Text = topic.Body;
    }
}
